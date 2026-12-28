<!--
  When a timed automation runs: a time of day, on the days picked – or, set to once, on a date.
  The days: a preset, or with Custom each of them.
-->
<script lang="ts">
	import { Segmented } from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import Dial from './Dial.svelte';
	import { choice, clockDial, panel, side } from './styles';
	import { EVERY_DAY, WEEKDAYS, WEEKEND, WORKDAYS, localParts } from '../automations';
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
	/** Picking single days: open when the days are none of the presets. */
	let custom = $state(untrack(() => !DAY_PRESETS.some((p) => p.days === form.days)));
	const today = $derived(localParts(now).day);
	const tomorrow = $derived(localParts(now + 86400).day);
</script>

<div class={panel}>
	<Dial bind:value={form.minute} {...clockDial} />
	<div class={side}>
		<Segmented
			label="Repeat"
			size="sm"
			value={form.once ? 'once' : 'repeat'}
			options={[
				{ value: 'repeat', label: 'Repeat' },
				{ value: 'once', label: 'Once' }
			]}
			onchange={(v) => form.setOnce(v === 'once')}
		/>
		{#if form.once}
			<div class="grid grid-cols-3 gap-1">
				<button type="button" class={choice(form.day === today)} onclick={() => (form.day = today)}>
					Today
				</button>
				<button
					type="button"
					class={choice(form.day === tomorrow)}
					onclick={() => (form.day = tomorrow)}
				>
					Tomorrow
				</button>
				<input
					type="date"
					class={choice(form.day !== today && form.day !== tomorrow, 'px-1')}
					aria-label="Date"
					min={today}
					bind:value={form.day}
					required
				/>
			</div>
			{#if !form.value}<p class="m-0 text-xs text-warn">That time has passed.</p>{/if}
		{:else}
			<div class="grid grid-cols-4 gap-1" role="group" aria-label="Days">
				{#each DAY_PRESETS as p (p.days)}
					{const on = $derived(!custom && form.days === p.days)}
					<button
						type="button"
						class={choice(on)}
						aria-pressed={on}
						onclick={() => ((form.days = p.days), (custom = false))}
					>
						{p.label}
					</button>
				{/each}
				<button
					type="button"
					class={choice(custom)}
					aria-pressed={custom}
					onclick={() => (custom = true)}
				>
					Custom
				</button>
			</div>
			{#if custom}
				<div class="grid grid-cols-7 gap-1" role="group" aria-label="Single days">
					{#each [1, 2, 3, 4, 5, 6, 0] as d (d)}
						{const on = $derived(!!(form.days & (1 << d)))}
						<button
							type="button"
							class={choice(on, 'px-0')}
							aria-label={WEEKDAYS[d]}
							aria-pressed={on}
							onclick={() => (form.days ^= 1 << d)}
						>
							<span class="sm:hidden">{WEEKDAYS[d].slice(0, 2)}</span><span
								class="hidden sm:inline"
							>
								{WEEKDAYS[d]}
							</span>
						</button>
					{/each}
				</div>
			{/if}
			{#if !form.days}<p class="m-0 text-xs text-warn">Pick at least one day.</p>{/if}
		{/if}
	</div>
</div>
