<!--
  The automations page without a kind (AutomationsWidget): first the next runs of the timed ones on
  the hub's clock (schedule.ts), a row of tiles that scrolls sideways: the first opens the week view
  (`weekHref`), the others edit their automation (`onedit`); then a tile per kind, opening its list
  (`kindHref`). Kept short: more is a tap away.
-->
<script lang="ts">
	import CalendarDays from '@lucide/svelte/icons/calendar-days';
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import { Notice } from '#sdk/device-ui';
	import { inText, timeText, type Clock, type Rule } from '../automations';
	import {
		CLOCK_UNSET,
		KINDS,
		actionText,
		kindOf,
		whenText,
		type Kind,
		type Lists
	} from './describe';
	import { DAY, hubClock, runs, weekdayIn } from './schedule';

	let {
		rules: ruleList,
		lists,
		clock: hubTime,
		kindHref,
		weekHref,
		onedit
	}: {
		rules: Rule[];
		lists: Lists;
		clock: Clock;
		kindHref: (kind: Kind) => string;
		weekHref: string;
		onedit: (rule: Rule) => void;
	} = $props();

	/** How many runs the upcoming list shows, within the coming week. */
	const NEXT = 3;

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
						failing: of.filter((r) => r.enabled && r.problem).length
					}
				];
			})
		) as Record<Kind, { all: number; failing: number }>
	);

	const DAY_NAMES = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
	const dayText = (day: number) =>
		day === 0 ? 'Today' : day === 1 ? 'Tomorrow' : clock ? DAY_NAMES[weekdayIn(clock, day)] : '';
	const next = $derived(clock ? runs(ruleList, clock, 0, 7 * DAY).slice(0, NEXT) : []);
	/** Timed ones are on but wait for the hub's clock. */
	const unsynced = $derived(
		!hubTime.synced && ruleList.some((r) => r.enabled && kindOf(r.trigger) === 'timed')
	);
</script>

<div class="grid gap-6">
	<section class="grid min-w-0 gap-3">
		<h2 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">Upcoming</h2>
		{#if unsynced}<Notice tone="warn">{CLOCK_UNSET}</Notice>{/if}
		<ul class="m-0 flex snap-x list-none gap-3 overflow-x-auto p-0 pb-1">
			<li class="w-40 shrink-0 snap-start">
				<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
				<a
					href={weekHref}
					class="group grid h-full w-full content-between gap-2 rounded-2xl border border-accent/30 bg-accent-soft p-4 text-accent no-underline transition-colors hover:border-accent/60"
				>
					<CalendarDays size={20} />
					<span class="flex items-center gap-1 text-sm font-semibold">
						Week view
						<ChevronRight
							size={16}
							class="ml-auto shrink-0 transition-transform group-hover:translate-x-0.5"
						/>
					</span>
				</a>
				<!-- eslint-enable svelte/no-navigation-without-resolve -->
			</li>
			{#if !unsynced}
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
								<span class="truncate text-xs text-muted">
									{run.rule.actions.map((a) => actionText(a, lists)).join(', ')}
								</span>
							</span>
						</button>
					</li>
				{:else}
					<li class="flex w-52 shrink-0 items-center p-2 text-sm text-muted">
						No timed automation runs in the coming week.
					</li>
				{/each}
			{/if}
		</ul>
	</section>

	<section class="grid gap-3">
		<h2 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">By trigger</h2>
		<div class="grid gap-2 sm:grid-cols-3 sm:gap-3">
			{#each KINDS as k (k.id)}
				{const c = $derived(counts[k.id])}
				<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
				<a
					href={kindHref(k.id)}
					class="group flex items-center gap-3 rounded-2xl border border-border bg-surface p-3 text-fg no-underline shadow-card transition-colors hover:bg-surface-2"
				>
					<span
						class="grid size-9 shrink-0 place-items-center rounded-xl bg-accent-soft text-accent"
					>
						<k.icon size={18} />
					</span>
					<span class="grid min-w-0 flex-1">
						<span class="font-semibold">{k.plural}</span>
						{#if c.failing}
							<span class="text-xs text-warn">{c.failing} not running</span>
						{/if}
					</span>
					<span class="text-sm text-muted tabular-nums">{c.all || 'None'}</span>
					<ChevronRight
						size={16}
						class="shrink-0 text-muted transition-transform group-hover:translate-x-0.5"
					/>
				</a>
				<!-- eslint-enable svelte/no-navigation-without-resolve -->
			{/each}
		</div>
	</section>
</div>
