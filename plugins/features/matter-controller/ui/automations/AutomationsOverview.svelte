<!--
  The automations page without a kind (AutomationsWidget): first the next runs of the timed ones on
  the hub's clock (schedule.ts), a row of tiles that scrolls sideways, a tap editing the automation
  (`onedit`); then a tile per kind, opening its list (`kindHref`).
-->
<script lang="ts">
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import { Notice } from '#sdk/device-ui';
	import { inText, timeText, type Clock, type Rule } from '../automations';
	import { KINDS, actionText, kindOf, whenText, type Kind, type Lists } from './describe';
	import { DAY, hubClock, runs, weekdayIn } from './schedule';

	let {
		rules: ruleList,
		lists,
		clock: hubTime,
		kindHref,
		onedit
	}: {
		rules: Rule[];
		lists: Lists;
		clock: Clock;
		kindHref: (kind: Kind) => string;
		onedit: (rule: Rule) => void;
	} = $props();

	/** How many runs the upcoming list shows, within the coming week. */
	const NEXT = 6;

	const clock = $derived(hubClock(hubTime));
	const name = (rule: Rule) => rule.name || whenText(rule.trigger, lists);

	const counts = $derived(
		Object.fromEntries(
			KINDS.map((k) => {
				const of = ruleList.filter((r) => kindOf(r.trigger) === k.id);
				return [
					k.id,
					{
						all: of.length,
						on: of.filter((r) => r.enabled).length,
						failing: of.filter((r) => r.enabled && r.problem).length
					}
				];
			})
		) as Record<Kind, { all: number; on: number; failing: number }>
	);

	const DAY_NAMES = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
	const dayText = (day: number) =>
		day === 0 ? 'Today' : day === 1 ? 'Tomorrow' : clock ? DAY_NAMES[weekdayIn(clock, day)] : '';
	const next = $derived(clock ? runs(ruleList, clock, 0, 7 * DAY).slice(0, NEXT) : []);
	const hasTimed = $derived(counts.timed.on > 0);
</script>

<div class="grid gap-4">
	<section class="grid min-w-0 gap-2">
		<h2 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">Upcoming</h2>
		{#if !hubTime.synced && hasTimed}
			<Notice tone="warn"
				>The hub’s clock is not set yet – timed automations start once it is.</Notice
			>
		{:else if next.length}
			<ul class="m-0 flex snap-x list-none gap-3 overflow-x-auto p-0 pb-1">
				{#each next as run, i (i)}
					<li class="w-52 shrink-0 snap-start">
						<button
							type="button"
							class="grid h-full w-full cursor-pointer gap-2 rounded-2xl border border-border bg-surface p-4 text-left text-fg shadow-card transition-colors hover:bg-surface-2"
							onclick={() => onedit(run.rule)}
						>
							<span class="flex items-baseline gap-2 tabular-nums">
								<span class="text-lg font-semibold">{timeText(run.minute)}</span>
								<span class="text-xs text-muted">{dayText(run.day)}</span>
								{#if run.in < DAY}
									<span class="ml-auto text-xs text-muted">{inText(run.in * 60)}</span>
								{/if}
							</span>
							<span class="grid min-w-0 gap-0.5 text-sm">
								<span class="truncate font-semibold">{name(run.rule)}</span>
								<span class="truncate text-xs text-muted"
									>{run.rule.actions.map((a) => actionText(a, lists)).join(', ')}</span
								>
							</span>
						</button>
					</li>
				{/each}
			</ul>
		{:else}
			<p class="m-0 text-sm text-muted">No timed automation runs in the coming week.</p>
		{/if}
	</section>

	<div class="grid gap-3 sm:grid-cols-3">
		{#each KINDS as k (k.id)}
			{@const c = counts[k.id]}
			<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
			<a
				href={kindHref(k.id)}
				class="group flex items-start gap-3 rounded-2xl border border-border bg-surface p-4 text-fg no-underline shadow-card transition-colors hover:bg-surface-2"
			>
				<span class="grid size-9 shrink-0 place-items-center rounded-xl bg-accent-soft text-accent">
					<k.icon size={18} />
				</span>
				<span class="grid min-w-0 flex-1 gap-0.5">
					<span class="flex items-center gap-1 font-semibold">
						{k.plural}
						<ChevronRight
							size={16}
							class="ml-auto shrink-0 text-muted transition-transform group-hover:translate-x-0.5"
						/>
					</span>
					<span class="text-xs text-muted">{k.text}</span>
					<span class="mt-1 text-sm tabular-nums">
						{#if c.all}
							{c.all} automation{c.all === 1 ? '' : 's'}{#if c.on < c.all}<span class="text-muted"
									>, {c.all - c.on} off</span
								>{/if}
						{:else}
							<span class="text-muted">None yet</span>
						{/if}
					</span>
					{#if c.failing}
						<span class="text-xs text-warn">{c.failing} not running</span>
					{/if}
				</span>
			</a>
			<!-- eslint-enable svelte/no-navigation-without-resolve -->
		{/each}
	</div>
</div>
