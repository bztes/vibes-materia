<!--
  Pairing a device into the hub's fabric. Keeps going (and its status) when closed meanwhile.
  The code is typed or scanned from the device's QR code: live from the camera where the browser
  allows it (HTTPS), else from a photo.
-->
<script lang="ts">
	import ScanQrCode from '@lucide/svelte/icons/scan-qr-code';
	import { api, Button, Dialog, errorText, Input, Notice } from '#sdk/device-ui';
	import { liveCamera, qrCamera, readQr } from './qr-scan';

	let { open = $bindable(false), onpaired }: { open?: boolean; onpaired?: () => void } = $props();

	let code = $state('');
	let name = $state('');
	let status = $state<{ tone: 'info' | 'ok' | 'err'; text: string }>();
	let busy = $state(false);
	let scanning = $state(false);
	let photo = $state<HTMLInputElement>();

	function scan() {
		status = undefined;
		if (liveCamera()) scanning = true;
		else photo?.click();
	}

	/** Takes a scanned text if it is a Matter QR code. */
	function scanned(text: string) {
		scanning = false;
		text = text.trim();
		if (/^MT:/i.test(text)) {
			code = text.toUpperCase();
			status = undefined;
		} else status = { tone: 'err', text: 'That is not a Matter QR code.' };
	}

	function cameraFailed(e: unknown) {
		scanning = false;
		status = { tone: 'err', text: `No camera: ${errorText(e)}` };
	}

	function close() {
		open = false;
		scanning = false;
		if (!busy) status = undefined;
	}

	async function fromPhoto(e: Event & { currentTarget: HTMLInputElement }) {
		const input = e.currentTarget;
		const file = input.files?.[0];
		input.value = '';
		if (!file) return;
		try {
			const image = await createImageBitmap(file);
			const text = await readQr(image);
			image.close();
			if (text) scanned(text);
			else status = { tone: 'err', text: 'No QR code found in the photo – try again closer.' };
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
		}
	}

	async function pair() {
		busy = true;
		status = { tone: 'info', text: 'Pairing – keep the device close, this takes up to a minute…' };
		try {
			await api('/api/v1/controller/pair', { body: { code: code.trim(), name: name.trim() } });
			for (let i = 0; i < 60; i++) {
				await new Promise((r) => setTimeout(r, 2000));
				const s = await api<{ state: string; error?: string }>('/api/v1/controller/pair');
				if (s.state === 'done') {
					status = { tone: 'ok', text: `${name.trim() || 'Device'} paired.` };
					code = name = '';
					onpaired?.();
					return;
				}
				if (s.state === 'failed')
					throw new Error(`Pairing failed${s.error ? `: ${s.error}` : ''}.`);
			}
			throw new Error('Pairing timed out.');
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
		} finally {
			busy = false;
		}
	}
</script>

<Dialog bind:open title="Pair a device" onsubmit={pair} onclose={close}>
	<div class="grid gap-3">
		{#if scanning}
			<div class="grid gap-2">
				<video
					{@attach qrCamera(scanned, cameraFailed)}
					muted
					playsinline
					class="aspect-square w-full rounded-lg bg-black object-cover"
				></video>
				<p class="m-0 text-xs text-muted">Hold the device's QR code in front of the camera.</p>
				<Button size="sm" class="justify-self-start" onclick={() => (scanning = false)}
					>Cancel scan</Button
				>
			</div>
		{/if}
		<div class="grid gap-1 text-sm">
			<label for="pair-code" class="text-muted">Pairing code or QR payload</label>
			<div class="flex gap-2">
				<Input
					id="pair-code"
					mono
					class="flex-1"
					placeholder="3497-011-2332"
					bind:value={code}
					disabled={busy}
					required
				/>
				{#if !scanning}
					<Button type="button" disabled={busy} onclick={scan}
						><ScanQrCode size={16} />Scan QR code</Button
					>
				{/if}
			</div>
			<input
				bind:this={photo}
				type="file"
				accept="image/*"
				capture="environment"
				class="hidden"
				onchange={fromPhoto}
			/>
		</div>
		<label class="grid gap-1 text-sm">
			<span class="text-muted">Name</span>
			<Input placeholder="Desk lamp" bind:value={name} disabled={busy} />
		</label>
		{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}
	</div>
	{#snippet footer()}
		<Button variant="primary" type="submit" disabled={busy || !code.trim()}
			>{busy ? 'Pairing…' : 'Pair'}</Button
		>
		<Button variant="ghost" onclick={close}>{status?.tone === 'ok' ? 'Done' : 'Close'}</Button>
	{/snippet}
</Dialog>
