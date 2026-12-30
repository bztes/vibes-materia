<!--
  All controls of a device or one part of it (a card, see parts.ts), opened by a tap on its tile: per endpoint the control of
  every cluster it serves (see clusters/index.ts) and its readings, then those of its sensors; in
  the header what other plugins offer for it (spot `device-actions`, e.g. its history). Opened with `show(card)`;
  follows the device's state as the list is polled.
-->
<script lang="ts">
	import WifiOff from '@lucide/svelte/icons/wifi-off';
	import { Dialog, Notice, Spot } from '#sdk/device-ui';
	import { canRun } from '../automations';
	import { controlsOf, readingsOf, splitEndpoints } from '../clusters';
	import { ago, type Endpoint, type Node } from '../matter';
	import type { Card } from '../parts';
	import ReadingTile from './ReadingTile.svelte';
	import { partLabels } from './tiles';

	let {
		cards,
		runner,
		errors
	}: {
		/** All cards, as last polled. */
		cards: Card[];
		/** Sends an action for the card, then refreshes the list. */
		runner: (card: Card) => (action: () => Promise<unknown>) => void;
		/** Per card: what its last action failed with. */
		errors: Record<string, string>;
	} = $props();

	let key = $state<string>();
	let open = $state(false);

	const card = $derived(cards.find((c) => c.key === key));
	const node = $derived(card?.node);

	export function show(c: Card) {
		key = c.key;
		open = true;
	}
</script>

<Dialog bind:open title={node?.name ?? 'Device'}>
	{#snippet actions()}
		{#if node}<Spot name="device-actions" context={{ node: node.id, name: node.name }} />{/if}
	{/snippet}
	{#if card && node}
		{const { ctrl, sensors } = $derived(splitEndpoints(node))}
		{const online = $derived(node.state === 'online')}
		{const run = $derived(runner(card))}
		{const names = $derived(partLabels(ctrl))}
		<div class="grid gap-5">
			{#if node.state === 'offline'}
				<Notice tone="err">
					<span class="flex items-center gap-1.5">
						<WifiOff size={14} class="shrink-0" />
						{node.lastSeenAgo != null ? `Offline · last seen ${ago(node.lastSeenAgo)}` : 'Offline'}
					</span>
				</Notice>
			{:else if !online}
				<Notice tone="info">Connecting…</Notice>
			{/if}
			{#each ctrl as ep, i (ep.id)}
				<section
					class={['grid min-w-0 gap-4', i > 0 && 'border-t border-border/70 pt-4']}
					aria-label={names[i]}
				>
					{#if ctrl.length > 1}<h3 class="m-0 truncate text-sm font-semibold">{names[i]}</h3>{/if}
					{#each controlsOf(ep) as { cluster, component: Control } (cluster)}
						<Control node={node.id} {ep} disabled={!online} readonly={!canRun(ep)} {run} />
					{/each}
					{@render readings(node, [ep])}
				</section>
			{/each}
			<!-- Readings of all sensor endpoints together: a climate sensor is one thing to people. -->
			{@render readings(node, sensors)}
			{#if errors[card.key]}<Notice tone="err">{errors[card.key]}</Notice>{/if}
		</div>
	{/if}
</Dialog>

{#snippet readings(n: Node, eps: Endpoint[])}
	{const all = $derived(eps.flatMap((ep) => readingsOf(ep).map((r) => ({ ep, r }))))}
	{#if all.length}
		<div class="grid grid-cols-2 gap-2">
			{#each all as { ep, r } (`${ep.id}-${r.metric}`)}
				<ReadingTile node={n.id} {ep} reading={r} />
			{/each}
		</div>
	{/if}
{/snippet}
