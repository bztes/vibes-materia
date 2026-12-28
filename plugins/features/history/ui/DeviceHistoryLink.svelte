<!-- In a device's dialog header: links to the history page of the device; nothing without a history. -->
<script lang="ts">
	import ChartLine from '@lucide/svelte/icons/chart-line';
	import { button, type DeviceContext } from '#sdk/device-ui';
	import { catalogDevice, loadCatalog } from './catalog.svelte';

	let props: DeviceContext = $props();

	$effect(() => void loadCatalog());

	const device = $derived(catalogDevice(props));
</script>

{#if device?.series.length}
	<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
	<a
		href="#/history?{new URLSearchParams({ device: device.id })}"
		class={button({ variant: 'ghost', size: 'icon', class: 'text-muted hover:text-fg' })}
		title="History"
		aria-label="History"
	>
		<ChartLine size={18} />
	</a>
{/if}
