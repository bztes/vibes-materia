<!--
  A device's settings, in tabs: rename and tag it (edit access; the dashboard can group by tags) or
  remove it from the hub's fabric (full access), link it to other devices (devices capability),
  share it.
  Opened with `edit(node)`.
-->
<script lang="ts">
	import {
		api,
		ConfirmDialog,
		can,
		Dialog,
		DialogTab,
		errorText,
		Input,
		Notice,
		type DialogTabDef
	} from '#sdk/device-ui';
	import { allowed, FULL } from '../access';
	import { visibleEndpoints } from '../clusters';
	import { linkGroups } from './links';
	import { allTags, typeName, updateNode, type Node } from '../matter';
	import LinksEditor from './LinksEditor.svelte';
	import SharePanel, { type ShareEndpoint } from '../sharing/SharePanel.svelte';
	import TagsInput from '../TagsInput.svelte';

	let {
		nodes,
		onchanged
	}: {
		/** All paired devices: tags to suggest, devices to link to. */
		nodes: Node[];
		/** After a save or remove, with what was done. */
		onchanged: (done: string) => unknown;
	} = $props();

	interface Draft {
		id: number;
		name: string;
		tags: string[];
	}
	let draft = $state<Draft>();
	let open = $state(false);
	let busy = $state(false);
	let error = $state<string>();
	let sharing = $state<SharePanel>();

	const known = $derived(allTags(nodes));
	const editing = $derived(nodes.find((n) => n.id === draft?.id));
	const linkable = $derived.by(() => {
		const n = editing;
		if (!n || !can('devices')) return false;
		const eps = n.endpoints.filter((ep) => ep.clientClusters?.length);
		return eps.some((ep) => linkGroups(n, ep, nodes, eps.length > 1).length);
	});
	const tabs = $derived<DialogTabDef[]>([
		{ id: 'general', label: 'General' },
		...(linkable ? [{ id: 'links', label: 'Links' }] : []),
		{ id: 'sharing', label: 'Sharing' }
	]);

	export function edit(n: Node) {
		draft = { id: n.id, name: n.name, tags: [...(n.tags ?? [])] };
		open = true;
		error = undefined;
	}

	async function run(fn: () => Promise<unknown>, done: string) {
		busy = true;
		error = undefined;
		try {
			await fn();
			open = false;
			await onchanged(done);
		} catch (e) {
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	function save() {
		const d = draft;
		if (!d) return;
		const name = d.name.trim();
		void run(async () => {
			await updateNode(d.id, { name, tags: d.tags, ...sharing?.changes() });
		}, `${name} saved.`);
	}

	function shareEndpoints(n: Node): ShareEndpoint[] | undefined {
		const eps = visibleEndpoints(n);
		return eps.length > 1
			? eps.map((ep) => ({
					id: ep.id,
					label: `${typeName(ep) || 'Part'} · ${ep.id}`,
					share: ep.share ?? {}
				}))
			: undefined;
	}

	function remove() {
		const n = editing;
		if (!n) return;
		void run(
			() => api(`/api/v1/controller/nodes/${n.id}`, { method: 'DELETE' }),
			`${n.name} removed. If it was offline, factory-reset it before pairing it again.`
		);
	}
</script>

<Dialog
	bind:open
	title="Edit device"
	onsubmit={save}
	submit={busy ? 'Saving…' : 'Save'}
	submitDisabled={busy}
	{tabs}
>
	{#if draft}
		<DialogTab id="general" class="grid gap-3">
			<label class="grid gap-1 text-sm">
				<span class="text-muted">Name</span>
				<Input maxlength={31} required bind:value={draft.name} />
			</label>
			<div class="grid gap-1 text-sm">
				<span class="text-muted">Tags – the dashboard can group devices by them</span>
				<TagsInput bind:tags={draft.tags} {known} id="espm-tags" />
			</div>
			{#if editing && allowed(editing.access, FULL)}
				<ConfirmDialog
					label="Remove device…"
					disabled={busy}
					title="Remove {editing.name}?"
					confirm="Remove"
					onconfirm={remove}
				>
					The hub asks the device to leave its network and forgets it, with its automations and the
					sharing of it.
				</ConfirmDialog>
			{/if}
		</DialogTab>
		{#if editing}
			{#if linkable}
				<DialogTab id="links"><LinksEditor node={editing} {nodes} /></DialogTab>
			{/if}
			<DialogTab id="sharing">
				<SharePanel
					bind:this={sharing}
					item={editing}
					kind="device"
					endpoints={shareEndpoints(editing)}
				/>
			</DialogTab>
		{/if}
		{#if error}<div class="mt-3"><Notice tone="err">{error}</Notice></div>{/if}
	{/if}
</Dialog>
