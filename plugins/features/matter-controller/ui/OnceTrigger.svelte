<!-- When a one-off automation runs: in some minutes, or at a date and time. -->
<script lang="ts">
	import { Segmented } from '#sdk/device-ui';
	import Dial from './Dial.svelte';
	import { choice, clockDial, durationDial, hint, panel, side } from './styles';
	import { inText, localParts, onceText } from './automations';
	import type { OnceForm } from './triggers.svelte';

	let {
		form,
		now
	}: {
		form: OnceForm;
		/** The hub's Unix time. */
		now: number;
	} = $props();

	const IN_PRESETS = [5, 10, 15, 30, 60, 120];
	const today = $derived(localParts(now).day);
	const tomorrow = $derived(localParts(now + 86400).day);
</script>

<Segmented
	label="When"
	bind:value={() => form.mode, (v) => (form.mode = v as 'in' | 'at')}
	options={[
		{ value: 'in', label: 'Countdown' },
		{ value: 'at', label: 'Date and time' }
	]}
/>
<div class={panel}>
	{#if form.mode === 'in'}
		<Dial bind:value={form.inMinutes} {...durationDial} min={1} max={720} label="From now" />
		<div class={side}>
			<div class="grid grid-cols-3 gap-1">
				{#each IN_PRESETS as n (n)}
					<button
						type="button"
						class={choice(form.inMinutes === n)}
						onclick={() => (form.inMinutes = n)}>{n < 60 ? `${n} min` : `${n / 60} h`}</button
					>
				{/each}
			</div>
			<p class="m-0 text-sm text-muted">
				Runs at <span class="font-medium text-fg">{onceText(now + form.inMinutes * 60, now)}</span>
			</p>
		</div>
	{:else}
		<Dial bind:value={form.atMinute} {...clockDial} />
		<div class={side}>
			<div class="grid grid-cols-3 gap-1">
				<button
					type="button"
					class={choice(form.atDay === today)}
					onclick={() => (form.atDay = today)}>Today</button
				>
				<button
					type="button"
					class={choice(form.atDay === tomorrow)}
					onclick={() => (form.atDay = tomorrow)}>Tomorrow</button
				>
				<input
					type="date"
					class="{choice(form.atDay !== today && form.atDay !== tomorrow)} px-1"
					aria-label="Date"
					min={today}
					bind:value={form.atDay}
					required
				/>
			</div>
			{#if form.atUnix > Date.now() / 1000}
				<p class="m-0 text-sm text-muted">
					Runs <span class="font-medium text-fg">{onceText(form.atUnix, now)}</span>, {inText(
						form.atUnix - now
					)}
				</p>
			{:else}
				<p class="m-0 text-sm text-warn">That time has passed.</p>
			{/if}
		</div>
	{/if}
</div>
<p class={hint}>Runs once, then switches itself off.</p>
