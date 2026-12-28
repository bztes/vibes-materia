<!--
  The "+" of the controller's pages (dashboard, automations, devices), the same on each: asks
  first what to add – a scene, an automation of each kind, (device managers) a paired device – as tiles in
  a dialog, grouped by what they are, then opens its dialog. What can't be added now stays there, disabled with its reason.
  Fetches what it needs when opened.
-->
<script lang="ts">
	import Plus from '@lucide/svelte/icons/plus';
	import PlugZap from '@lucide/svelte/icons/plug-zap';
	import Sparkles from '@lucide/svelte/icons/sparkles';
	import type { Component } from 'svelte';
	import { api, Button, Dialog, errorText, can } from '#sdk/device-ui';
	import AutomationDialog from './automations/AutomationDialog.svelte';
	import PairDialog from './devices/PairDialog.svelte';
	import SceneDialog from './automations/SceneDialog.svelte';
	import { listsOf } from './automations/data.svelte';
	import { allTags, type Node } from './matter';
	import { switchables, type Clock, type Rule, type Scene } from './automations';
	import { hasTargets, KINDS, missingFor, type Kind } from './automations/describe';

	let {
		automations = false,
		onchanged
	}: {
		/** Scenes and automations: the hub has them. */
		automations?: boolean;
		/** After something was added; for an automation with its message. */
		onchanged?: (text?: string) => void;
	} = $props();

	interface Item {
		label: string;
		/** One line on what it is. */
		description: string;
		// eslint-disable-next-line @typescript-eslint/no-explicit-any
		icon: Component<any>;
		onclick: () => void;
		/** Why it can't be added now. */
		disabled?: string;
	}

	interface Group {
		title: string;
		items: Item[];
	}

	interface Loaded {
		nodes: Node[];
		scenes: { scenes: Scene[]; max: number };
		rules: { rules: Rule[]; clock: Clock; max: number };
	}

	let open = $state(false);
	let loaded = $state<Loaded>();
	let error = $state<string>();
	let sceneDialog = $state<SceneDialog>();
	let automation = $state<Kind>();
	let pairing = $state(false);

	async function show() {
		open = true;
		error = undefined;
		if (!automations) return;
		try {
			const [nodes, scenes, rules] = await Promise.all([
				api<{ nodes: Node[] }>('/api/v1/controller/nodes'),
				api<Loaded['scenes']>('/api/v1/controller/scenes'),
				api<Loaded['rules']>('/api/v1/controller/automations')
			]);
			loaded = { nodes: nodes.nodes, scenes, rules };
		} catch (e) {
			error = errorText(e);
		}
	}

	const nodes = $derived(loaded?.nodes ?? []);
	const lists = $derived(listsOf(nodes, loaded?.scenes.scenes ?? []));
	const targets = $derived(switchables(nodes));

	function sceneMissing({ scenes }: Loaded) {
		if (scenes.scenes.length >= scenes.max) return `At most ${scenes.max} scenes`;
		if (!targets.length) return 'No devices you may switch yet';
	}

	function automationMissing({ rules }: Loaded, kind: Kind) {
		if (rules.rules.length >= rules.max) return `At most ${rules.max} automations`;
		if (!hasTargets(lists)) return 'No devices you may control yet';
		return missingFor(lists, kind);
	}

	const groups = $derived.by((): Group[] => {
		const groups: Group[] = [];
		if (automations) {
			const wait = error ?? 'Loading…';
			groups.push(
				{
					title: 'Scenes',
					items: [
						{
							label: 'New scene',
							description: 'Several devices at once, e.g. “Movie night”',
							icon: Sparkles,
							onclick: () => sceneDialog?.create(),
							disabled: loaded ? sceneMissing(loaded) : wait
						}
					]
				},
				{
					title: 'Automations',
					items: KINDS.map((k) => ({
						label: `${k.title} automation`,
						description: k.text,
						icon: k.icon,
						onclick: () => (automation = k.id),
						disabled: loaded ? automationMissing(loaded, k.id) : wait
					}))
				}
			);
		}
		if (can('devices'))
			groups.push({
				title: 'Devices',
				items: [
					{
						label: 'Pair device',
						description: 'A new Matter device, with its pairing code',
						icon: PlugZap,
						onclick: () => (pairing = true)
					}
				]
			});
		return groups;
	});
</script>

{#if groups.length}
	<Button
		size="icon"
		variant="ghost"
		class="text-muted hover:text-fg"
		aria-label="Add"
		title="Add"
		aria-haspopup="dialog"
		onclick={show}
	>
		<Plus size={18} />
	</Button>
	<Dialog bind:open title="Add">
		<div class="flex flex-col gap-4">
			{#each groups as group (group.title)}
				<section class="flex flex-col gap-2">
					{#if groups.length > 1}
						<h3 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">
							{group.title}
						</h3>
					{/if}
					<div class="grid grid-cols-[repeat(auto-fill,minmax(10rem,1fr))] gap-2">
						{#each group.items as item (item.label)}
							<button
								type="button"
								disabled={!!item.disabled}
								class="flex min-h-28 cursor-pointer flex-col items-start gap-2 rounded-xl border border-border bg-surface p-3 text-left transition-colors hover:border-accent/40 hover:bg-accent-soft/50 disabled:cursor-default disabled:opacity-50 disabled:hover:border-border disabled:hover:bg-surface"
								onclick={() => {
									open = false;
									item.onclick();
								}}
							>
								<span
									class="grid size-10 place-items-center rounded-full bg-accent-soft text-accent"
								>
									<item.icon size={20} />
								</span>
								<span class="text-base font-semibold">{item.label}</span>
								<span class="text-xs text-muted">{item.disabled ?? item.description}</span>
							</button>
						{/each}
					</div>
				</section>
			{/each}
		</div>
	</Dialog>
{/if}

{#if automations}
	<SceneDialog bind:this={sceneDialog} {targets} onchanged={() => onchanged?.()} />
	{#if automation && loaded}
		<AutomationDialog
			kind={automation}
			{lists}
			knownTags={allTags(loaded.rules.rules)}
			now={loaded.rules.clock.now}
			onclose={() => (automation = undefined)}
			onsaved={(text) => onchanged?.(text)}
		/>
	{/if}
{/if}
{#if can('devices')}
	<PairDialog bind:open={pairing} onpaired={onchanged} />
{/if}
