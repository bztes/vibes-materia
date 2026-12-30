<!--
  A device's settings, in tabs: rename and tag it (edit access; the dashboard can group by tags) or
  remove it from the hub's fabric (full access), name and tag its parts (parts.ts), link it to other devices (devices capability),
  share it.
  Opened with `edit(node)`, for one of its parts with `edit(node, endpoint)`.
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
	import { tick } from 'svelte';
	import { allowed, EDIT, FULL } from '../access';
	import { linkGroups } from './links';
	import { deviceTags, updateNode, type Node } from '../matter';
	import { defaultPartName, partsOf, shareEndpoints } from '../parts';
	import LinksEditor from './LinksEditor.svelte';
	import SharePanel from '../sharing/SharePanel.svelte';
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
		/** Its parts the account may edit; `index`: which one, for the name it has without its own. */
		parts: { id: number; index: number; name: string; tags: string[] }[];
	}
	let draft = $state<Draft>();
	let open = $state(false);
	let tab = $state<string>();
	let busy = $state(false);
	let error = $state<string>();
	let sharing = $state<SharePanel>();

	const known = $derived(deviceTags(nodes));
	const editing = $derived(nodes.find((n) => n.id === draft?.id));
	const linkable = $derived.by(() => {
		const n = editing;
		if (!n || !can('devices')) return false;
		const eps = n.endpoints.filter((ep) => ep.clientClusters?.length);
		return eps.some((ep) => linkGroups(n, ep, nodes, eps.length > 1).length);
	});
	const tabs = $derived<DialogTabDef[]>([
		{ id: 'general', label: 'General' },
		...(draft?.parts.length ? [{ id: 'parts', label: 'Parts' }] : []),
		...(linkable ? [{ id: 'links', label: 'Links' }] : []),
		{ id: 'sharing', label: 'Sharing' }
	]);

	export async function edit(n: Node, part?: number) {
		draft = {
			id: n.id,
			name: n.name,
			tags: [...(n.tags ?? [])],
			parts: partsOf(n).flatMap((ep, index) =>
				allowed(ep.access, EDIT)
					? [{ id: ep.id, index, name: ep.name ?? '', tags: [...(ep.tags ?? [])] }]
					: []
			)
		};
		const toPart = draft.parts.some((p) => p.id === part);
		tab = toPart ? 'parts' : undefined;
		open = true;
		error = undefined;
		if (!toPart) return;
		await tick();
		document.getElementById(`espm-part-${part}`)?.scrollIntoView({ block: 'nearest' });
	}

	/** Only the parts that changed, so that others' edits of the rest stay. */
	function partChanges(d: Draft) {
		const changed = d.parts.flatMap(({ id, name, tags }) => {
			const ep = editing?.endpoints.find((e) => e.id === id);
			const same =
				name.trim() === (ep?.name ?? '') && JSON.stringify(tags) === JSON.stringify(ep?.tags ?? []);
			return same ? [] : [[id, { name: name.trim(), tags }] as const];
		});
		return changed.length ? Object.fromEntries(changed) : undefined;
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
			await updateNode(d.id, {
				name,
				tags: d.tags,
				parts: partChanges(d),
				...sharing?.changes()
			});
		}, `${name} saved.`);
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
	bind:tab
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
		{#if draft.parts.length}
			<DialogTab id="parts" class="grid gap-4">
				<p class="m-0 text-sm text-muted">
					Each part has its own card on the dashboard. Without a name or tags of its own it takes
					the device’s.
				</p>
				{#each draft.parts as part (part.id)}
					{const fallback = $derived(defaultPartName(draft.name, part.index))}
					<fieldset
						id="espm-part-{part.id}"
						class="m-0 grid min-w-0 gap-2 border-0 border-t border-border/70 p-0 pt-4 text-sm"
						aria-label={part.name || fallback}
					>
						<label class="grid gap-1">
							<span class="text-muted">Name of part {part.index + 1}</span>
							<Input maxlength={31} placeholder={fallback} bind:value={part.name} />
						</label>
						<div class="grid gap-1">
							<span class="text-muted">Tags</span>
							<TagsInput bind:tags={part.tags} {known} id="espm-part-tags-{part.id}" />
						</div>
					</fieldset>
				{/each}
			</DialogTab>
		{/if}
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
