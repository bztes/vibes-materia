/**
 * Reads a QR code from a camera frame or a photo: with the browser's BarcodeDetector where it has
 * one, else with a small decoder in JS (iOS Safari, Firefox), loaded only then.
 */
import type { Attachment } from 'svelte/attachments';

interface Detector {
	detect(source: CanvasImageSource): Promise<{ rawValue: string }[]>;
}
declare const BarcodeDetector:
	| {
			new (opts: { formats: string[] }): Detector;
			getSupportedFormats(): Promise<string[]>;
	  }
	| undefined;

let native: Promise<Detector | undefined> | undefined;

function detector() {
	native ??= (async () => {
		try {
			if (typeof BarcodeDetector === 'undefined') return;
			if (!(await BarcodeDetector.getSupportedFormats()).includes('qr_code')) return;
			return new BarcodeDetector({ formats: ['qr_code'] });
		} catch {
			return;
		}
	})();
	return native;
}

let decoder: Promise<typeof import('qr/decode.js').default> | undefined;
let canvas: HTMLCanvasElement | undefined;
let ctx: CanvasRenderingContext2D | undefined;

/** The text of the QR code in `source`, if found; decodes ≤ `maxSide` px for ≤ `timeLimit` ms. */
export async function readQr(
	source: HTMLVideoElement | ImageBitmap,
	maxSide = 2048,
	timeLimit = 500
): Promise<string | undefined> {
	const [width, height] =
		source instanceof HTMLVideoElement
			? [source.videoWidth, source.videoHeight]
			: [source.width, source.height];
	if (!width || !height) return;
	const d = await detector();
	if (d) {
		try {
			return (await d.detect(source))[0]?.rawValue;
		} catch {
			native = Promise.resolve(undefined); // Use the JS decoder from now on.
		}
	}
	const decode = await (decoder ??= import('qr/decode.js').then((m) => m.default));
	const scale = Math.min(1, maxSide / Math.max(width, height));
	const w = Math.round(width * scale);
	const h = Math.round(height * scale);
	canvas ??= document.createElement('canvas');
	ctx ??= canvas.getContext('2d', { willReadFrequently: true })!;
	if (canvas.width !== w || canvas.height !== h) {
		canvas.width = w;
		canvas.height = h;
	}
	ctx.drawImage(source, 0, 0, w, h);
	try {
		return decode(
			{ width: w, height: h, data: ctx.getImageData(0, 0, w, h).data },
			{ effort: Infinity, timeLimit }
		);
	} catch {
		return;
	}
}

/** A live camera works only in a secure context (HTTPS); elsewhere a photo is taken instead. */
export const liveCamera = () => !!navigator.mediaDevices?.getUserMedia;

/** Turns on continuous autofocus if offered: Android Chrome may otherwise stay focused too far. */
async function autofocus(track: MediaStreamTrack) {
	const modes = (track.getCapabilities?.() as { focusMode?: string[] }).focusMode;
	if (!modes?.includes('continuous')) return;
	try {
		await track.applyConstraints({
			advanced: [{ focusMode: 'continuous' } as MediaTrackConstraintSet]
		});
	} catch {
		// Not every camera accepts it.
	}
}

/** Shows the camera in a `<video>` and scans its frames until a QR code is found. */
export const qrCamera =
	(onText: (text: string) => void, onError: (e: unknown) => void): Attachment<HTMLVideoElement> =>
	(video) => {
		let timer: ReturnType<typeof setTimeout>;
		let stopped = false;
		const media = navigator.mediaDevices.getUserMedia({
			video: { facingMode: 'environment', width: { ideal: 1280 }, height: { ideal: 720 } },
			audio: false
		});

		// The JS decoder blocks while it runs: waiting at least as long keeps the camera view smooth.
		const tick = async () => {
			const start = performance.now();
			let text: string | undefined;
			try {
				text = await readQr(video, 1280, 80);
			} catch (e) {
				if (!stopped) onError(e);
				return;
			}
			if (stopped) return;
			if (text) onText(text);
			else timer = setTimeout(tick, Math.max(50, performance.now() - start));
		};

		media
			.then(async (stream) => {
				if (stopped) return;
				const track = stream.getVideoTracks()[0];
				if (track) void autofocus(track);
				video.srcObject = stream;
				await video.play();
				tick();
			})
			.catch((e) => !stopped && onError(e));

		return () => {
			stopped = true;
			clearTimeout(timer);
			media.then((s) => s.getTracks().forEach((t) => t.stop())).catch(() => {});
			if (canvas) canvas.width = canvas.height = 0;
		};
	};
