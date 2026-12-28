<!--
  Picking one of a list on a screen of its own: while nothing is picked (or after Change) the
  options as lines to tap, by group; once picked, that one line with Change – the screen's further
  choices follow below it.
-->
<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import type { SelectGroup } from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import NavRow from './NavRow.svelte';
	import { list, optionRow, sectionTitle } from './styles';

	let {
		groups,
		value,
		label,
		onpick
	}: {
		groups: SelectGroup[];
		/** The picked option's value; empty: none yet. */
		value: string;
		/** What is picked, e.g. "Device". */
		label: string;
		onpick: (value: string) => void;
	} = $props();

	const options = $derived(groups.flatMap((g) => g.options));
	const picked = $derived(options.find((o) => o.value === value));
	let choosing = $state(untrack(() => !value));
	const open = $derived(choosing || !picked);

	type Option = SelectGroup['options'][number];
	const detail = (o: Option) => [o.description, ...(o.meta ?? [])].filter(Boolean).join(' · ');
</script>

{#snippet option(o: Option, on: boolean)}
	{const d = $derived(detail(o))}
	<span class="grid min-w-0 flex-1 gap-0.5">
		<span class="truncate text-sm font-medium">{o.label}</span>
		{#if o.warning}<span class="truncate text-xs text-warn">{o.warning}</span>
		{:else if d}<span class="truncate text-xs text-muted">{d}</span>{/if}
	</span>
	{#if on}<Check size={18} class="shrink-0 text-accent" />{/if}
{/snippet}

{#if open}
	<div class="grid gap-4" role="radiogroup" aria-label={label}>
		{#each groups as g, i (i)}
			<section class="grid gap-1.5">
				{#if g.label}<h4 class={sectionTitle}>{g.label}</h4>{/if}
				<div class={list}>
					{#each g.options as o (o.value)}
						{const on = $derived(o.value === value)}
						<button
							type="button"
							role="radio"
							aria-checked={on}
							class={optionRow(on)}
							onclick={() => ((choosing = false), onpick(o.value))}
						>
							{@render option(o, on)}
						</button>
					{/each}
				</div>
			</section>
		{/each}
	</div>
{:else if picked}
	<div class={list}>
		<NavRow {label} value={picked.label}>
			{#snippet trailing()}
				<button
					type="button"
					class="shrink-0 rounded-md px-2 py-2 text-sm font-medium text-accent hover:bg-accent-soft/40"
					onclick={() => (choosing = true)}
				>
					Change
				</button>
			{/snippet}
		</NavRow>
	</div>
{/if}
