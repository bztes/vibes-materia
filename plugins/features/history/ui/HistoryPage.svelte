<!-- The history page: a tile per device; `?device=` (a tile, a value's popup) shows its charts. -->
<script lang="ts">
	import ChartLine from '@lucide/svelte/icons/chart-line';
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import { Badge, Notice, Spinner, route } from '#sdk/device-ui';
	import HistoryView from './HistoryView.svelte';
	import { catalog, loadCatalog } from './catalog.svelte';
	import { valueText } from './kinds';
	import { isDiagnostic, seriesKey, seriesLabels } from './sources';

	/** Current values shown on a tile. */
	const PREVIEW = 3;

	$effect(() => void loadCatalog());

	// This device first, then the paired ones by name.
	const devices = $derived(
		[...(catalog.current?.devices ?? [])].sort(
			(a, b) => Number(b.own) - Number(a.own) || a.name.localeCompare(b.name)
		)
	);
	const linked = $derived(route.query.get('device'));
	// The only device needs no tile to pick it.
	const device = $derived(
		devices.find((d) => d.id === linked) ?? (devices.length === 1 ? devices[0] : undefined)
	);
</script>

{#snippet back(name: string)}
	<a
		href="#/history"
		class="-ml-1 flex min-w-0 items-center gap-1 rounded font-semibold hover:text-accent"
		title="All devices"
	>
		<ChevronLeft size={18} class="shrink-0" />
		<span class="truncate">{name}</span>
	</a>
{/snippet}

{#if device}
	{#key device.id}
		<HistoryView device={device.id} title={devices.length > 1 ? back : undefined} />
	{/key}
{:else if catalog.error && !catalog.current}
	<Notice tone="err">{catalog.error}</Notice>
{:else if catalog.current === undefined}
	<div class="flex justify-center py-10"><Spinner /></div>
{:else if !devices.length}
	<Notice>No values to show yet.</Notice>
{:else}
	<div class="grid grid-cols-[repeat(auto-fill,minmax(14rem,1fr))] gap-3">
		{#each devices as d (d.id)}
			{@const values = d.series.filter((s) => !isDiagnostic(s))}
			{@const label = seriesLabels(d.series)}
			<a
				href="#/history?device={encodeURIComponent(d.id)}"
				class="flex min-w-0 flex-col gap-2 rounded-card border border-border bg-surface p-3 shadow-card transition-colors hover:border-accent"
			>
				<span class="flex min-w-0 items-center gap-2">
					<ChartLine size={18} class="shrink-0 text-muted" />
					<span class="truncate font-semibold" title={d.name}>{d.name}</span>
					{#if d.own}
						<Badge class="ml-auto shrink-0 px-1.5 py-px text-xs font-normal">this device</Badge>
					{/if}
				</span>
				{#if values.length}
					<span class="flex flex-col gap-0.5 text-sm">
						{#each values.slice(0, PREVIEW) as s (seriesKey(s))}
							<span class="flex min-w-0 items-baseline gap-2">
								<span class="truncate text-muted">{label(s)}</span>
								<span class="ml-auto shrink-0 tabular-nums">{valueText(s, s.value)}</span>
							</span>
						{/each}
					</span>
				{/if}
				<span class="mt-auto text-xs text-muted">
					{d.series.length}
					{d.series.length === 1 ? 'value' : 'values'}
				</span>
			</a>
		{/each}
	</div>
{/if}
