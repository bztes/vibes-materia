<!--
  A device's settings (admins): rename it, tag it (the dashboard can group by tags), link it to other
  devices or remove it from the hub's fabric. Opened with `edit(node)`.
-->
<script lang="ts">
	import { api, Button, Dialog, errorText, Input, Notice } from '#sdk/device-ui';
	import { allTags, updateNode, type Node } from './matter';
	import LinksEditor from './LinksEditor.svelte';
	import TagsInput from './TagsInput.svelte';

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
	let confirmDelete = $state(false);
	let busy = $state(false);
	let error = $state<string>();

	const known = $derived(allTags(nodes));
	const editing = $derived(nodes.find((n) => n.id === draft?.id));

	export function edit(n: Node) {
		draft = { id: n.id, name: n.name, tags: [...(n.tags ?? [])] };
		open = true;
		confirmDelete = false;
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
		void run(() => updateNode(d.id, { name, tags: d.tags }), `${name} saved.`);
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

<Dialog bind:open title="Edit device" onsubmit={save}>
	{#if draft}
		<div class="grid gap-3">
			<label class="grid gap-1 text-sm">
				<span class="text-muted">Name</span>
				<Input maxlength={31} required bind:value={draft.name} />
			</label>
			<div class="grid gap-1 text-sm">
				<span class="text-muted">Tags – the dashboard can group devices by them</span>
				<TagsInput bind:tags={draft.tags} {known} id="espm-tags" />
			</div>
			{#if editing && open}<LinksEditor node={editing} {nodes} />{/if}
			{#if confirmDelete}
				<p class="m-0 text-sm text-muted">
					The hub asks the device to leave its network and forgets it, with its automations and the
					accounts’ access to it.
				</p>
			{/if}
			{#if error}<Notice tone="err">{error}</Notice>{/if}
		</div>
	{/if}
	{#snippet footer()}
		<Button variant="primary" type="submit" disabled={busy}>{busy ? 'Saving…' : 'Save'}</Button>
		<Button variant="ghost" onclick={() => (open = false)}>Cancel</Button>
		{#if editing}
			{#if confirmDelete}
				<Button variant="danger" class="ml-auto" disabled={busy} onclick={remove}
					>Remove {editing.name}</Button
				>
			{:else}
				<Button variant="ghost" class="ml-auto text-err" onclick={() => (confirmDelete = true)}
					>Remove…</Button
				>
			{/if}
		{/if}
	{/snippet}
</Dialog>
