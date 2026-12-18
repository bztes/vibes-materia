<!-- Color Control cluster (0x0300): color temperature slider (tunable white). -->
<script lang="ts">
	import Range from './Range.svelte';
	import { ACTIONS, kelvin, send, WARMTH_TRACK } from '../actions';
	import type { ClusterProps } from './types';

	let { node, ep, disabled = false, readonly = false, run }: ClusterProps = $props();

	// Fewer mireds = cooler.
	const minK = $derived(kelvin(ep.colorTempMax || 500));
	const maxK = $derived(kelvin(ep.colorTempMin || 153));
	const value = $derived(ep.colorTemperature ? kelvin(ep.colorTemperature) : minK);

	const setKelvin = (k: number) => run(() => send(node, ep.id, ACTIONS.colorTemperature.op(k)));
</script>

<!-- Only for lights that report a color temperature (hue/saturation-only lights don't). -->
{#if ep.colorTemperature !== undefined}
	<Range
		label="Warmth"
		format={(k) => `${k} K`}
		track={WARMTH_TRACK}
		min={minK}
		max={maxK}
		step={100}
		{value}
		{disabled}
		{readonly}
		onchange={setKelvin}
	/>
{/if}
