<!-- What starts a button automation: a button and a gesture. -->
<script lang="ts">
	import { Segmented, Select } from '#sdk/device-ui';
	import { deviceGroups, type Gesture } from '../automations';
	import { GESTURES, type Lists } from './describe';
	import type { ButtonForm } from './triggers.svelte';

	let { form, lists }: { form: ButtonForm; lists: Lists } = $props();

	const groups = $derived(deviceGroups(lists.buttons));
</script>

<Select
	aria-label="Button"
	placeholder="Button…"
	value={form.button}
	{groups}
	onchange={({ currentTarget: { value: v } }) => (form.button = v)}
/>
{#if form.button}
	<Segmented
		label="Gesture"
		bind:value={() => form.gesture, (g) => (form.picked = g as Gesture)}
		options={GESTURES.filter((g) => g.id !== 'double' || !form.noDouble).map((g) => ({
			value: g.id,
			label: g.short
		}))}
	/>
{/if}
