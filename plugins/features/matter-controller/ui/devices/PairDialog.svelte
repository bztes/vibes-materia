<!--
  Pairing a device into the hub's fabric, step by step: the code first, then (once paired) its name
  and tags, then who it is shared with – saved together at the end. Pairing keeps going (and its
  status) when closed meanwhile; closed after it, the device stays paired as the hub named it.
  The code is typed or scanned from the device's QR code: live from the camera where the browser
  allows it (HTTPS), else from a photo.
-->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import ScanQrCode from '@lucide/svelte/icons/scan-qr-code';
	import { api, Button, Dialog, errorText, Input, Notice } from '#sdk/device-ui';
	import { shareEndpoints } from '../clusters';
	import { allTags, updateNode, type Node } from '../matter';
	import SharePanel from '../sharing/SharePanel.svelte';
	import TagsInput from '../TagsInput.svelte';
	import { liveCamera, qrCamera, readQr } from './qr-scan';

	let { open = $bindable(false), onpaired }: { open?: boolean; onpaired?: () => void } = $props();

	type Step = 'code' | 'details' | 'share';
	const STEPS: Record<Step, { title: string; submit: string; busy?: string }> = {
		code: { title: 'Pair a device', submit: 'Pair', busy: 'Pairing…' },
		details: { title: 'Name the device', submit: 'Next' },
		share: { title: 'Share the device', submit: 'Save', busy: 'Saving…' }
	};
	const ORDER = Object.keys(STEPS) as Step[];

	let step = $state<Step>('code');
	let code = $state('');
	let status = $state<{ tone: 'info' | 'ok' | 'err'; text: string }>();
	let busy = $state(false);
	let scanning = $state(false);
	let photo = $state<HTMLInputElement>();
	/** The paired device, the draft of its name and tags, and the tags in use (as suggestions). */
	let paired = $state<{ node: Node; name: string; tags: string[]; known: string[] }>();
	let sharing = $state<SharePanel>();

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

	function reset() {
		step = 'code';
		code = '';
		paired = undefined;
		status = undefined;
	}

	function close() {
		open = false;
		scanning = false;
		if (!busy) reset();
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
			const { nodeId } = await api<{ nodeId: number }>('/api/v1/controller/pair', {
				body: { code: code.trim() }
			});
			for (let i = 0; i < 60; i++) {
				await new Promise((r) => setTimeout(r, 2000));
				const s = await api<{ state: string; error?: string }>('/api/v1/controller/pair');
				if (s.state === 'done') return await loadPaired(nodeId);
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

	async function loadPaired(id: number) {
		onpaired?.();
		const { nodes } = await api<{ nodes: Node[] }>('/api/v1/controller/nodes');
		const node = nodes.find((n) => n.id === id);
		if (!node) throw new Error('Paired, but the hub does not list the device yet.');
		paired = { node, name: node.name, tags: [...(node.tags ?? [])], known: allTags(nodes) };
		code = '';
		status = { tone: 'ok', text: 'Paired. Give it a name and tags.' };
		step = 'details';
	}

	async function save() {
		const p = paired;
		if (!p) return;
		busy = true;
		status = undefined;
		try {
			await updateNode(p.node.id, {
				name: p.name.trim(),
				tags: p.tags,
				...sharing?.changes()
			});
			onpaired?.();
			open = false;
			reset();
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
		} finally {
			busy = false;
		}
	}

	function submit() {
		if (step === 'code') void pair();
		else if (step === 'details') {
			status = undefined;
			step = 'share';
		} else void save();
	}
</script>

<Dialog
	bind:open
	title={STEPS[step].title}
	onsubmit={submit}
	onclose={close}
	submit={(busy && STEPS[step].busy) || STEPS[step].submit}
	submitDisabled={busy || (step === 'code' && !code.trim())}
	cancel={step === 'code' ? 'Cancel' : 'Close'}
>
	{#snippet actions()}
		{#if step === 'share'}
			<Button size="sm" variant="ghost" aria-label="Back" onclick={() => (step = 'details')}
				><ChevronLeft size={16} /></Button
			>
		{/if}
	{/snippet}
	<div class="grid gap-3">
		<p class="m-0 text-xs text-muted">Step {ORDER.indexOf(step) + 1} of {ORDER.length}</p>
		{#if step === 'code'}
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
		{:else if paired}
			<!-- Both steps stay rendered, so going back keeps the sharing draft. -->
			<div class="grid gap-3" class:hidden={step !== 'details'}>
				<label class="grid gap-1 text-sm">
					<span class="text-muted">Name</span>
					<Input placeholder="Desk lamp" maxlength={31} required bind:value={paired.name} />
				</label>
				<div class="grid gap-1 text-sm">
					<span class="text-muted">Tags – the dashboard can group devices by them</span>
					<TagsInput bind:tags={paired.tags} known={paired.known} id="espm-pair-tags" />
				</div>
			</div>
			<div class:hidden={step !== 'share'}>
				<SharePanel
					bind:this={sharing}
					item={paired.node}
					kind="device"
					endpoints={shareEndpoints(paired.node)}
				/>
			</div>
		{/if}
		{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}
	</div>
</Dialog>
