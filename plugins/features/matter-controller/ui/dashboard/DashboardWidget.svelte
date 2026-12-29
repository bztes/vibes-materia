<!--
  The dashboard: devices as status tiles (DeviceTile), grouped by their tags (a device with several
  shows in each group), with the scenes whose devices all share a group's tag at its top and the
  others in a row above. A tap on a tile opens its controls (ControlsDialog), on its icon switches
  it; held (or right-clicked, Shift+Enter), a scene or (device managers) a tile opens its settings.
  Its "+" (AddMenu, the same on every page of the controller) goes into the page header.
-->
<script lang="ts">
	import { untrack } from 'svelte';
	import { Poll, errorText, pageHeader, can } from '#sdk/device-ui';
	import AddMenu from '../AddMenu.svelte';
	import ControlsDialog from './ControlsDialog.svelte';
	import DeviceDialog from '../devices/DeviceDialog.svelte';
	import DeviceTile from './DeviceTile.svelte';
	import SceneDialog from '../automations/SceneDialog.svelte';
	import SceneTiles from './SceneTiles.svelte';
	import { canRun, switchables, type Scene } from '../automations';
	import { sceneTags } from './scenes';
	import { allowed, EDIT } from '../access';
	import { CLUSTER, allTags, invoke, type Node } from '../matter';
	import { tile } from './tiles';

	let {
		scenes: withScenes = false
	}: {
		/** Show and make scenes: the hub has them with automations on. */
		scenes?: boolean;
	} = $props();

	const nodes = new Poll<{ nodes: Node[] }>('/api/v1/controller/nodes', 4000);
	// Fixed by the build, so polled or not for the widget's whole life.
	const scenes = untrack(() => withScenes)
		? new Poll<{ scenes: Scene[]; max: number }>('/api/v1/controller/scenes', 15000)
		: undefined;
	let errors = $state<Record<number, string>>({});

	const all = $derived(nodes.current?.nodes ?? []);
	/** Hold a tile to open its settings: rename and tag it with edit access, share it with full. */
	const editable = (n: Node) => allowed(n.access, EDIT);
	/** Per device its tile, a switch on its way already applied; none without anything to show. */
	const tiles = $derived(
		new Map(
			all.flatMap((n) => {
				const t = tile(shown(n), canRun);
				return t ? [[n.id, t] as const] : [];
			})
		)
	);
	/** Only devices with something to switch, set or read; the rest live in the admin page. */
	const list = $derived(all.filter((n) => tiles.has(n.id)));
	const hidden = $derived(all.length - list.length);
	const tags = $derived(allTags(list));

	const targets = $derived(switchables(all));
	const sceneList = $derived((scenes?.current?.scenes ?? []).filter((s) => s.members.length));
	const sceneTagsOf = $derived(new Map(sceneList.map((s) => [s.id, sceneTags(s, all)])));
	/** In no group: their devices share no tag. */
	const looseScenes = $derived(sceneList.filter((s) => !sceneTagsOf.get(s.id)?.length));

	interface Group {
		title: string;
		nodes: Node[];
		scenes: Scene[];
	}
	const groups: Group[] = $derived.by(() => {
		if (!tags.length) return [{ title: 'Devices', nodes: list, scenes: [] }];
		const untagged = list.filter((n) => !n.tags?.length);
		return [
			...tags.map((tag) => ({
				title: tag,
				nodes: list.filter((n) => n.tags?.includes(tag)),
				scenes: sceneList.filter((s) => sceneTagsOf.get(s.id)?.includes(tag))
			})),
			...(untagged.length ? [{ title: 'Other', nodes: untagged, scenes: [] }] : [])
		];
	});

	let sceneDialog = $state<SceneDialog>();
	let deviceDialog = $state<DeviceDialog>();
	let controls = $state<ControlsDialog>();

	/** No page header (a preview): the "+" goes above the groups. */
	const inHeader = pageHeader(add);

	const refreshAll = () => Promise.all([scenes?.refresh(), nodes.refresh()]);

	/** Switched from a tile's icon, shown so until the list reports it. */
	let switching = $state<Record<number, { ep: number; on: boolean }>>({});

	/** The device as its tile shows it: a switch on its way already applied. */
	function shown(n: Node): Node {
		const s = switching[n.id];
		if (!s) return n;
		return {
			...n,
			endpoints: n.endpoints.map((ep) => (ep.id === s.ep ? { ...ep, on: s.on } : ep))
		};
	}

	async function toggle(n: Node, ep: number, on: boolean) {
		switching[n.id] = { ep, on };
		await runner(n)(() => invoke(n.id, ep, CLUSTER.onOff, on ? 1 : 0));
		delete switching[n.id];
	}

	/** Send an action, then refresh once the subscription had time to report the change. */
	function runner(node: Node) {
		return async (action: () => Promise<unknown>) => {
			delete errors[node.id];
			try {
				await action();
				await new Promise((r) => setTimeout(r, 1200));
			} catch (e) {
				errors[node.id] = errorText(e);
			}
			await nodes.refresh();
		};
	}
</script>

{#snippet add()}
	<AddMenu automations={withScenes} onchanged={refreshAll} />
{/snippet}

{#snippet sceneTiles(list: Scene[])}
	<SceneTiles scenes={list} onedit={(s) => sceneDialog?.edit(s)} onactivated={refreshAll} />
{/snippet}

{#if !inHeader}<div class="mb-3 flex justify-end">{@render add()}</div>{/if}

{#if list.length}
	<div class="grid gap-6">
		{#if looseScenes.length}
			<section class="grid gap-2" aria-label="Scenes">
				<h3 class="m-0 flex items-baseline gap-2 px-1 text-base font-semibold">
					Scenes
					{#if sceneList.some((s) => allowed(s.access, EDIT))}
						<span class="truncate text-xs font-normal text-muted">Hold one to edit it</span>
					{/if}
				</h3>
				{@render sceneTiles(looseScenes)}
			</section>
		{:else if scenes?.error}
			<p class="text-sm text-err">{scenes.error}</p>
		{/if}
		{#each groups as group (group.title)}
			<section class="grid gap-2" aria-label={group.title}>
				{#if tags.length}
					<h3 class="m-0 px-1 text-base font-semibold">
						{group.title} <span class="font-normal text-muted">· {group.nodes.length}</span>
					</h3>
				{/if}
				{@render sceneTiles(group.scenes)}
				<ul
					class="m-0 grid list-none grid-flow-row-dense auto-rows-[minmax(4.5rem,auto)] grid-cols-[repeat(auto-fill,minmax(9rem,1fr))] gap-2 p-0 sm:grid-cols-[repeat(auto-fill,minmax(12rem,1fr))]"
				>
					{#each group.nodes as node (node.id)}
						{const t = $derived(tiles.get(node.id)!)}
						<DeviceTile
							{node}
							tile={t}
							busy={!!switching[node.id]}
							onopen={() => controls?.show(node)}
							onsettings={editable(node) ? () => deviceDialog?.edit(node) : undefined}
							ontoggle={(on) => t.toggle && toggle(node, t.toggle.id, on)}
						/>
					{/each}
				</ul>
			</section>
		{/each}
	</div>
{:else if nodes.current}
	<p class="text-sm text-muted">
		{hidden
			? 'None of the devices has anything to control here.'
			: can('devices')
				? 'No devices yet – pair one with +.'
				: 'No devices shared with you yet – ask an admin of this hub.'}
	</p>
{:else if nodes.error}
	<p class="text-sm text-err">{nodes.error}</p>
{/if}

<ControlsDialog bind:this={controls} nodes={all} {runner} {errors} />
{#if all.some(editable)}
	<DeviceDialog bind:this={deviceDialog} nodes={all} onchanged={() => nodes.refresh()} />
{/if}
{#if scenes}
	<SceneDialog bind:this={sceneDialog} {targets} onchanged={() => scenes.refresh()} />
{/if}
