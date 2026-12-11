<!-- When a repeating automation runs: a time of day, on the days picked. -->
<script lang="ts">
	import Dial from './Dial.svelte';
	import { choice, clockDial, panel, side } from './styles';
	import { EVERY_DAY, WEEKDAYS, WEEKEND, WORKDAYS } from './automations';
	import type { TimeForm } from './triggers.svelte';

	let { form }: { form: TimeForm } = $props();

	const DAY_PRESETS = [
		{ days: EVERY_DAY, label: 'Every day' },
		{ days: WORKDAYS, label: 'Mon–Fri' },
		{ days: WEEKEND, label: 'Weekend' }
	];
</script>

<div class={panel}>
	<Dial bind:value={form.minute} {...clockDial} />
	<div class={side}>
		<div class="grid grid-cols-7 gap-1" role="group" aria-label="Days">
			{#each [1, 2, 3, 4, 5, 6, 0] as d (d)}
				<button
					type="button"
					class={choice(!!(form.days & (1 << d)))}
					aria-pressed={!!(form.days & (1 << d))}
					onclick={() => (form.days ^= 1 << d)}>{WEEKDAYS[d]}</button
				>
			{/each}
		</div>
		<div class="grid grid-cols-3 gap-1">
			{#each DAY_PRESETS as p (p.days)}
				<button
					type="button"
					class={choice(form.days === p.days)}
					onclick={() => (form.days = p.days)}>{p.label}</button
				>
			{/each}
		</div>
		{#if !form.days}<p class="m-0 text-xs text-warn">Pick at least one day.</p>{/if}
	</div>
</div>
