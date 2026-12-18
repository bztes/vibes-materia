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

/** The text of the QR code in `source`, if one is found; the JS decoder gets at most `maxSide` px. */
export async function readQr(
	source: HTMLVideoElement | ImageBitmap,
	maxSide = 1024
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
		return decode({ width: w, height: h, data: ctx.getImageData(0, 0, w, h).data });
	} catch {
		return;
	}
}

/** A live camera works only in a secure context (HTTPS); elsewhere a photo is taken instead. */
export const liveCamera = () => !!navigator.mediaDevices?.getUserMedia;

/** Shows the camera in a `<video>` and scans its frames until a QR code is found. */
export const qrCamera =
	(onText: (text: string) => void, onError: (e: unknown) => void): Attachment<HTMLVideoElement> =>
	(video) => {
		let timer: ReturnType<typeof setTimeout>;
		let stopped = false;
		const media = navigator.mediaDevices.getUserMedia({
			video: { facingMode: 'environment' },
			audio: false
		});

		const tick = async () => {
			let text: string | undefined;
			try {
				text = await readQr(video, 640);
			} catch (e) {
				if (!stopped) onError(e);
				return;
			}
			if (stopped) return;
			if (text) onText(text);
			else timer = setTimeout(tick, 250);
		};

		media
			.then(async (stream) => {
				if (stopped) return;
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
