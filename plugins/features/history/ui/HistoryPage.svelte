<!-- The history page, not listed: `#/history/<device>` (from a device's dialog, a value's popup) shows its charts. -->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import { Loading, Notice } from '#sdk/device-ui';
	import HistoryView from './HistoryView.svelte';
	import { catalog, loadCatalog } from './catalog.svelte';

	let { device: id }: { /** The device's id, from the address. */ device?: string } = $props();

	$effect(() => void loadCatalog());

	const devices = $derived(catalog.current?.devices ?? []);
	// The only device needs no link to pick it.
	const device = $derived(
		devices.find((d) => d.id === id) ?? (devices.length === 1 ? devices[0] : undefined)
	);
</script>

{#snippet back(name: string)}
	<a
		href="#/"
		class="-ml-1 flex min-w-0 items-center gap-1 rounded font-semibold hover:text-accent"
		title="Dashboard"
	>
		<ChevronLeft size={18} class="shrink-0" />
		<span class="truncate">{name}</span>
	</a>
{/snippet}

{#if device}
	{#key device.id}
		<HistoryView device={device.id} title={back} />
	{/key}
{:else if catalog.error && !catalog.current}
	<Notice tone="err">{catalog.error}</Notice>
{:else if catalog.current === undefined}
	<Loading />
{:else if !devices.length}
	<Notice>No values to show yet.</Notice>
{:else}
	<Notice>Open a device’s history from its dialog on the dashboard.</Notice>
{/if}
