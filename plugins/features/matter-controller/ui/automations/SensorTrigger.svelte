<!--
  What starts a sensor automation: a value crossing a limit (or a state), held for some minutes –
  that dial only once asked for (most start right away).
-->
<script lang="ts">
	import { Segmented, Select } from '#sdk/device-ui';
	import Picker from './Picker.svelte';
	import { untrack } from 'svelte';
	import Dial from './Dial.svelte';
	import { durationDial, panel, side, withUnit } from './styles';
	import type { Cmp } from './watches';
	import { deviceGroups } from '../automations';
	import type { Lists } from './describe';
	import type { SensorForm } from './triggers.svelte';

	let { form, lists }: { form: SensorForm; lists: Lists } = $props();

	const groups = $derived(deviceGroups(lists.sensors));
	let held = $state(untrack(() => form.forMinutes > 0));
</script>

<div class="grid gap-2">
	<Picker {groups} value={form.sensor} label="Sensor" onpick={(v) => form.pickSensor(v)} />
	{#if form.ep && form.watches.length > 1}
		<Select
			aria-label="Value"
			value={form.watch?.key ?? ''}
			groups={[
				{
					label: '',
					options: form.watches.map((w) => ({ value: w.key, label: w.label(form.ep!) }))
				}
			]}
			onchange={({ currentTarget: { value: v } }) => form.pickWatch(v)}
		/>
	{/if}
</div>
{#if form.ep && form.watch}
	<div class={panel}>
		<div class="flex gap-3 empty:hidden">
			{#if form.watch.kind === 'number'}
				<Dial
					bind:value={() => form.threshold, (v) => (form.pickedThreshold = v)}
					min={form.watch.min}
					max={form.watch.max}
					step={form.watch.step}
					label={form.watch.label(form.ep)}
					format={withUnit(form.watch.unit)}
				/>
			{/if}
			{#if held}
				<Dial
					bind:value={form.forMinutes}
					{...durationDial}
					min={0}
					max={1440}
					label="Held for"
					caption={form.forMinutes ? 'for' : undefined}
					bare
				/>
			{/if}
		</div>
		<div class={side}>
			<Segmented
				label="Condition"
				bind:value={() => form.cmp, (v) => (form.cmp = v as Cmp)}
				options={form.watch.kind === 'number'
					? [
							{ value: 'below', label: 'Drops below' },
							{ value: 'above', label: 'Rises above' }
						]
					: form.states.map((s) => ({ value: s.cmp, label: s.label }))}
			/>
			{#if !held}
				<button
					type="button"
					class="justify-self-start py-2 text-sm font-medium text-accent hover:underline"
					onclick={() => (held = true)}
				>
					+ Only if it lasts a while
				</button>
			{/if}
		</div>
	</div>
{/if}
