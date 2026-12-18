<!--
  When a timed automation runs: a time of day, on the days picked – or, switched to once, on a date.
-->
<script lang="ts">
	import { Toggle } from '#sdk/device-ui';
	import Dial from './Dial.svelte';
	import { choice, clockDial, hint, panel, side } from './styles';
	import {
		EVERY_DAY,
		WEEKDAYS,
		WEEKEND,
		WORKDAYS,
		inText,
		localParts,
		onceText
	} from '../automations';
	import type { TimedForm } from './triggers.svelte';

	let {
		form,
		now
	}: {
		form: TimedForm;
		/** The hub's Unix time. */
		now: number;
	} = $props();

	const DAY_PRESETS = [
		{ days: EVERY_DAY, label: 'Every day' },
		{ days: WORKDAYS, label: 'Mon–Fri' },
		{ days: WEEKEND, label: 'Weekend' }
	];
	const today = $derived(localParts(now).day);
	const tomorrow = $derived(localParts(now + 86400).day);
</script>

<div class={panel}>
	<Dial bind:value={form.minute} {...clockDial} />
	<div class={side}>
		<label class="flex items-center gap-2 text-sm">
			<Toggle checked={form.once} label="Once" onchange={(on) => form.setOnce(on)} />
			Once
		</label>
		{#if form.once}
			<div class="grid grid-cols-3 gap-1">
				<button type="button" class={choice(form.day === today)} onclick={() => (form.day = today)}
					>Today</button
				>
				<button
					type="button"
					class={choice(form.day === tomorrow)}
					onclick={() => (form.day = tomorrow)}>Tomorrow</button
				>
				<input
					type="date"
					class="{choice(form.day !== today && form.day !== tomorrow)} px-1"
					aria-label="Date"
					min={today}
					bind:value={form.day}
					required
				/>
			</div>
			{#if form.value}
				<p class="m-0 text-sm text-muted">
					Runs <span class="font-medium text-fg">{onceText(form.at, now)}</span>, {inText(
						form.at - now
					)}
				</p>
			{:else}
				<p class="m-0 text-sm text-warn">That time has passed.</p>
			{/if}
			<p class={hint}>Runs once, then switches itself off.</p>
		{:else}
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
		{/if}
	</div>
</div>
