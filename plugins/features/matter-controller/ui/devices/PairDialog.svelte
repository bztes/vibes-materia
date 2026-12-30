<!--
  Pairing a device into the hub's fabric, one screen per step: the code first, then (once paired)
  its name, its tags, who it is shared with – saved together at the end. Pairing keeps going (and its
  status) when closed meanwhile; closed after it, the device stays paired as the hub named it.
  The code is typed or scanned from the device's QR code: live from the camera where the browser
  allows it (HTTPS), else from a photo.
-->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import Cpu from '@lucide/svelte/icons/cpu';
	import PencilLine from '@lucide/svelte/icons/pencil-line';
	import QrCode from '@lucide/svelte/icons/qr-code';
	import ScanQrCode from '@lucide/svelte/icons/scan-qr-code';
	import Tags from '@lucide/svelte/icons/tags';
	import Users from '@lucide/svelte/icons/users';
	import X from '@lucide/svelte/icons/x';
	import { api, Button, Dialog, errorText, Input, Notice } from '#sdk/device-ui';
	import { deviceTags, updateNode, type Node } from '../matter';
	import { shareEndpoints } from '../parts';
	import SharePanel from '../sharing/SharePanel.svelte';
	import TagsInput from '../TagsInput.svelte';
	import { liveCamera, qrCamera, readQr } from './qr-scan';

	let { open = $bindable(false), onpaired }: { open?: boolean; onpaired?: () => void } = $props();

	type Step = 'code' | 'name' | 'tags' | 'share';
	const STEPS: Record<Step, { submit: string; busy?: string; next?: Step; back?: Step }> = {
		code: { submit: 'Pair', busy: 'Pairing…' },
		name: { submit: 'Next', next: 'tags' },
		tags: { submit: 'Next', next: 'share', back: 'name' },
		share: { submit: 'Save', busy: 'Saving…', back: 'tags' }
	};

	let step = $state<Step>('code');
	let code = $state('');
	let error = $state<string>();
	let busy = $state(false);
	let scanning = $state(false);
	let photo = $state<HTMLInputElement>();
	/** The paired device, the draft of its name and tags, and the tags in use (as suggestions). */
	let paired = $state<{ node: Node; name: string; tags: string[]; known: string[] }>();
	let sharing = $state<SharePanel>();

	function scan() {
		error = undefined;
		if (liveCamera()) scanning = true;
		else photo?.click();
	}

	/** Takes a scanned text if it is a Matter QR code, and pairs with it right away. */
	function scanned(text: string) {
		scanning = false;
		text = text.trim();
		if (/^MT:/i.test(text)) {
			code = text.toUpperCase();
			if (!busy) void pair();
		} else error = 'That is not a Matter QR code.';
	}

	function cameraFailed(e: unknown) {
		scanning = false;
		error = `No camera: ${errorText(e)}`;
	}

	function reset() {
		step = 'code';
		code = '';
		paired = undefined;
		error = undefined;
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
			else error = 'No QR code found in the photo – try again closer.';
		} catch (e) {
			error = errorText(e);
		}
	}

	async function pair() {
		busy = true;
		error = undefined;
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
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	async function loadPaired(id: number) {
		onpaired?.();
		const { nodes } = await api<{ nodes: Node[] }>('/api/v1/controller/nodes');
		const node = nodes.find((n) => n.id === id);
		if (!node) throw new Error('Paired, but the hub does not list the device yet.');
		paired = { node, name: node.name, tags: [...(node.tags ?? [])], known: deviceTags(nodes) };
		code = '';
		step = 'name';
	}

	async function save() {
		const p = paired;
		if (!p) return;
		busy = true;
		error = undefined;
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
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	function submit() {
		const next = STEPS[step].next;
		if (step === 'code') void pair();
		else if (next) {
			error = undefined;
			step = next;
		} else void save();
	}

	function back() {
		error = undefined;
		step = STEPS[step].back ?? step;
	}
</script>

<!-- A step's heading: an icon in a circle, a title and a line about what to do. -->
{#snippet hero(Icon: typeof ScanQrCode, title: string, text: string)}
	<div class="grid justify-items-center gap-2 pt-2 text-center">
		<span class="grid size-12 place-items-center rounded-full bg-accent-soft text-accent">
			<Icon size={24} />
		</span>
		<h3 class="m-0 text-lg font-semibold">{title}</h3>
		<p class="m-0 max-w-xs text-sm text-muted">{text}</p>
	</div>
{/snippet}

<Dialog
	bind:open
	title="Add a device"
	onsubmit={submit}
	onclose={close}
	submit={(busy && STEPS[step].busy) || STEPS[step].submit}
	submitDisabled={busy || (step === 'code' && !code.trim())}
	cancel={step === 'code' ? 'Cancel' : 'Close'}
>
	{#snippet actions()}
		{#if STEPS[step].back && !busy}
			<Button size="sm" variant="ghost" aria-label="Back" onclick={back}>
				<ChevronLeft size={16} />
			</Button>
		{/if}
	{/snippet}
	<div class="flex flex-1 flex-col gap-6">
		{#if step === 'code' && busy}
			<!-- Pairing: it goes on when the dialog is closed, reopened it shows here again. -->
			<div class="grid flex-1 content-center justify-items-center gap-6 py-10 text-center">
				<span class="relative grid size-24 place-items-center">
					<span class="absolute inset-0 animate-ping rounded-full bg-accent/20"></span>
					<span
						class="relative grid size-20 place-items-center rounded-full bg-accent-soft text-accent"
					>
						<Cpu size={36} />
					</span>
				</span>
				<div class="grid gap-2">
					<h3 class="m-0 text-lg font-semibold">Connecting to the device…</h3>
					<p class="m-0 max-w-xs text-sm text-muted">
						Keep it close and powered on – this takes up to a minute.
					</p>
				</div>
			</div>
		{:else if step === 'code'}
			{@render hero(
				ScanQrCode,
				'Scan the Matter QR code',
				'It is on the device or its box. Hold it steady and well-lit.'
			)}
			{#if scanning}
				<div
					class="relative mx-auto aspect-square w-full max-w-xs overflow-hidden rounded-card bg-black"
				>
					<video
						{@attach qrCamera(scanned, cameraFailed)}
						muted
						playsinline
						class="size-full object-cover"
					></video>
					<!-- The viewfinder: the frame stays clear, around it is dimmed. -->
					<div
						class="pointer-events-none absolute inset-10 rounded-2xl border-2 border-white/90 shadow-[0_0_0_100vmax_rgb(0_0_0/0.4)]"
					></div>
					<Button
						variant="ghost"
						size="icon"
						class="absolute top-2 right-2 rounded-full bg-black/50 text-white hover:bg-black/70"
						aria-label="Stop scanning"
						onclick={() => (scanning = false)}
					>
						<X size={18} />
					</Button>
					<p class="absolute inset-x-0 bottom-0 m-0 p-3 text-center text-sm text-white">
						Fit the QR code into the frame
					</p>
				</div>
			{:else}
				<button
					type="button"
					onclick={scan}
					class="mx-auto flex aspect-square w-full max-w-xs flex-col items-center justify-center gap-3 rounded-card border-2 border-dashed border-border-strong bg-surface-2/50 p-6 text-center transition-colors hover:border-accent hover:bg-accent-soft/40 focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-accent"
				>
					<QrCode size={72} class="text-muted" strokeWidth={1.25} />
					<span class="text-sm font-medium">
						{liveCamera() ? 'Tap to start the camera' : 'Tap to take a photo'}
					</span>
				</button>
			{/if}
			<div class="mt-auto grid gap-3">
				<div class="flex items-center gap-3 text-xs text-muted">
					<span class="h-px flex-1 bg-border"></span>no QR code? Type the code<span
						class="h-px flex-1 bg-border"
					></span>
				</div>
				<label class="grid gap-1 text-sm">
					<span class="text-muted">Pairing code</span>
					<Input mono placeholder="3497-011-2332" autocomplete="off" bind:value={code} required />
					<span class="text-xs text-muted">The 11-digit code printed next to the QR code.</span>
				</label>
			</div>
			<input
				bind:this={photo}
				type="file"
				accept="image/*"
				capture="environment"
				class="hidden"
				onchange={fromPhoto}
			/>
		{:else if paired}
			<!-- All steps stay rendered, so going back keeps their drafts. -->
			<div class={['grid gap-6', step !== 'name' && 'hidden']}>
				{@render hero(
					PencilLine,
					'Give it a name',
					'Paired! A unique name tells it apart from your other devices.'
				)}
				<label class="grid gap-1 text-sm">
					<span class="text-muted">Name</span>
					<Input placeholder="Desk lamp" maxlength={31} required bind:value={paired.name} />
				</label>
			</div>
			<div class={['grid gap-6', step !== 'tags' && 'hidden']}>
				{@render hero(
					Tags,
					'Where is it?',
					'Tags like a room group devices on the dashboard. You can skip this.'
				)}
				<TagsInput bind:tags={paired.tags} known={paired.known} chips id="espm-pair-tags" />
			</div>
			<div class={['grid gap-6', step !== 'share' && 'hidden']}>
				{@render hero(Users, 'Share it', 'Choose who else can see and use the device.')}
				<SharePanel
					bind:this={sharing}
					item={paired.node}
					kind="device"
					endpoints={shareEndpoints(paired.node)}
				/>
			</div>
		{/if}
		{#if error}<Notice tone="err">{error}</Notice>{/if}
	</div>
</Dialog>
