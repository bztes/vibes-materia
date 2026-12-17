<!--
  Paired devices (admins): state, last seen, battery, what the device is – rename it, tag it (the
  dashboard can group by tags), link it to other devices or remove it from the hub's fabric, all in
  its edit dialog. New ones are paired from the "+" (AddMenu, the same on every page of the
  controller) in the page header.
-->
<script lang="ts">
	import {
		api,
		Badge,
		Button,
		Dialog,
		errorText,
		formatDuration,
		Input,
		Notice,
		pageHeader,
		Poll
	} from '#sdk/device-ui';
	import { visibleEndpoints } from './clusters';
	import { ago, allTags, typeName, updateNode, type Node } from './matter';
	import AddMenu from './AddMenu.svelte';
	import LinksEditor from './LinksEditor.svelte';
	import TagsInput from './TagsInput.svelte';

	let {
		deviceUpdates = false,
		automations = false
	}: {
		/** The hub sends devices their firmware updates (Matter OTA provider). */
		deviceUpdates?: boolean;
		/** The hub has scenes and automations: the "+" offers them too. */
		automations?: boolean;
	} = $props();

	const nodes = new Poll<{ nodes: Node[] }>('/api/v1/controller/nodes', 10000);

	interface Draft {
		id: number;
		name: string;
		tags: string[];
	}
	let draft = $state<Draft>();
	let editOpen = $state(false);
	let confirmDelete = $state(false);
	let busy = $state(false);
	let status = $state<{ tone: 'ok' | 'err'; text: string }>();
	let filter = $state('');

	const list = $derived(nodes.current?.nodes ?? []);
	const searchable = $derived(list.length > 4);
	const known = $derived(allTags(list));
	const editing = $derived(list.find((n) => n.id === draft?.id));
	const shown = $derived.by(() => {
		const q = filter.trim().toLowerCase();
		if (!q) return list;
		return list.filter((n) =>
			[n.name, n.vendor, n.product, ...(n.tags ?? [])].some((s) => s?.toLowerCase().includes(q))
		);
	});

	function edit(n: Node) {
		draft = { id: n.id, name: n.name, tags: [...(n.tags ?? [])] };
		editOpen = true;
		confirmDelete = false;
		status = undefined;
	}

	async function run(fn: () => Promise<unknown>, done: string) {
		busy = true;
		status = undefined;
		try {
			await fn();
			status = { tone: 'ok', text: done };
			editOpen = false;
			await nodes.refresh();
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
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

	function checkUpdate(n: Node) {
		void run(
			() => api('/api/v1/controller/update', { method: 'POST', body: { node: n.id } }),
			n.update?.available
				? `${n.name} installs ${n.update.available}.`
				: `${n.name} is checking for an update.`
		);
	}

	const UPDATE_STEPS: Record<string, string> = {
		querying: 'Checking for an update',
		downloading: 'Downloading update',
		applying: 'Installing update',
		delayedOnApply: 'Update waits to install',
		rollingBack: 'Rolling back update'
	};

	const updateText = (n: Node) => {
		const step = n.update?.state && UPDATE_STEPS[n.update.state];
		if (!step) return undefined;
		return n.update?.state === 'downloading' && n.update.progress != null
			? `${step} ${n.update.progress} %`
			: step;
	};

	function seen(n: Node) {
		if (n.state === 'online') return 'Online';
		if (n.lastSeenAgo == null) return 'Not seen since the hub started';
		return `Last seen ${ago(n.lastSeenAgo)}`;
	}

	const batteryTone = (n: Node) =>
		n.batteryLevel === 'critical' || (n.battery != null && n.battery <= 10)
			? 'err'
			: n.batteryLevel === 'warning' || (n.battery != null && n.battery <= 25)
				? 'warn'
				: 'neutral';

	const what = (n: Node) => {
		const types = [...new Set(visibleEndpoints(n).map(typeName).filter(Boolean))].join(', ');
		return [n.vendor && n.product ? `${n.vendor} ${n.product}` : n.product, types]
			.filter(Boolean)
			.join(' · ');
	};

	/** No page header (a preview): the "+" goes above the list. */
	const inHeader = pageHeader(add);
</script>

{#snippet add()}
	<AddMenu {automations} onchanged={() => nodes.refresh()} />
{/snippet}

{#if nodes.current}
	{#if searchable || !inHeader}
		<div class="mb-3 flex flex-wrap items-center gap-2">
			{#if searchable}
				<Input
					class="flex-1"
					type="search"
					placeholder="Search name, product or tag…"
					aria-label="Search devices"
					bind:value={filter}
				/>
			{/if}
			{#if !inHeader}<div class="ml-auto">{@render add()}</div>{/if}
		</div>
	{/if}
	<ul class="grid gap-2">
		{#each shown as n (n.id)}
			<li class="grid gap-2 rounded-lg border border-border bg-surface-2/50 px-3 py-2.5">
				<div class="flex flex-wrap items-start gap-x-3 gap-y-1">
					<div class="min-w-0 flex-1">
						<div class="flex flex-wrap items-center gap-2">
							<span class="truncate font-medium">{n.name}</span>
							{#if n.state === 'offline'}<Badge tone="err">offline</Badge>
							{:else if n.state === 'connecting'}<Badge tone="info">connecting</Badge>{/if}
							{#if updateText(n)}<Badge tone="info">{updateText(n)}</Badge>
							{:else if n.update?.available}<Badge tone="warn">Update {n.update.available}</Badge
								>{/if}
							{#if n.battery != null || n.batteryLevel}
								<Badge tone={batteryTone(n)}
									>Battery {n.battery != null ? `${n.battery} %` : n.batteryLevel}</Badge
								>
							{/if}
						</div>
						<div class="truncate text-xs text-muted">{what(n) || `Node ${n.id}`}</div>
					</div>
					<div class="flex gap-1">
						{#if deviceUpdates && n.update && n.state === 'online'}
							<Button
								size="sm"
								variant="ghost"
								disabled={busy || !!updateText(n)}
								onclick={() => checkUpdate(n)}
								>{n.update.available ? 'Install update' : 'Check for update'}</Button
							>
						{/if}
						<Button size="sm" variant="ghost" onclick={() => edit(n)}>Edit</Button>
					</div>
				</div>
				{#if n.tags?.length}
					<div class="flex flex-wrap gap-1">
						{#each n.tags as tag (tag)}
							<span
								class="rounded-full bg-surface px-2 py-0.5 text-xs text-muted ring-1 ring-border"
								>{tag}</span
							>
						{/each}
					</div>
				{/if}
				<dl class="m-0 flex flex-wrap gap-x-4 gap-y-0.5 text-xs text-muted">
					<div title={n.lastSeen ? new Date(n.lastSeen * 1000).toLocaleString() : undefined}>
						{seen(n)}
					</div>
					<div>Node {n.id}</div>
					{#if n.softwareVersion}<div>Firmware {n.softwareVersion}</div>{/if}
					{#if n.diagnostics?.uptime != null}
						<div>Up {formatDuration(n.diagnostics.uptime)}</div>
					{/if}
					{#if n.diagnostics?.rebootCount != null}
						<div>{n.diagnostics.rebootCount} reboots</div>
					{/if}
				</dl>
			</li>
		{:else}
			<li class="text-sm text-muted">
				{list.length ? 'No device matches.' : 'No devices yet – pair one with +.'}
			</li>
		{/each}
	</ul>
	{#if status && !editOpen}<div class="mt-3">
			<Notice tone={status.tone}>{status.text}</Notice>
		</div>{/if}
{:else if nodes.error}
	<p class="text-sm text-err">{nodes.error}</p>
{/if}

<Dialog bind:open={editOpen} title="Edit device" onsubmit={save}>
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
			{#if editing && editOpen}<LinksEditor node={editing} nodes={list} />{/if}
			{#if confirmDelete}
				<p class="m-0 text-sm text-muted">
					The hub asks the device to leave its network and forgets it, with its automations and the
					accounts’ access to it.
				</p>
			{/if}
			{#if status?.tone === 'err'}<Notice tone="err">{status.text}</Notice>{/if}
		</div>
	{/if}
	{#snippet footer()}
		<Button variant="primary" type="submit" disabled={busy}>{busy ? 'Saving…' : 'Save'}</Button>
		<Button variant="ghost" onclick={() => (editOpen = false)}>Cancel</Button>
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
