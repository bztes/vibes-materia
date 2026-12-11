<!--
  The timed automations on the hub's clock (schedule.ts), as graphs: each of the next 7 days. A tap on a run opens it in AutomationDialog.
-->
<script lang="ts">
	import { Notice } from '#sdk/device-ui';
	import AutomationDialog from './AutomationDialog.svelte';
	import { AutomationData } from './data.svelte';
	import { presetOf, timeText, type Rule } from './automations';
	import { actionText, whenText } from './describe';
	import { DAY, hubClock, runs, weekdayIn } from './schedule';

	const data = new AutomationData();
	const { rules, nodes } = data;
	const lists = $derived(data.lists);
	const ruleList = $derived(rules.current?.rules ?? []);
	const clock = $derived(hubClock(rules.current?.clock));

	/** The open dialog: for a new automation, or the edited one. */
	let dialog = $state<{ rule?: Rule }>();
	let saved = $state('');
	/** Width of the week's day graphs in px, to lay their labelled events out in rows. */
	let graphWidth = $state(0);

	const name = (rule: Rule) => rule.name || whenText(rule.trigger, lists);

	/** Hour marks on a day's graph: every 3 hours, on phones every 6. */
	const TICKS: { at: number; h: number; minor: boolean }[] = [];
	for (let at = 180; at < DAY - 30; at += 180)
		TICKS.push({ at, h: at / 60, minor: at % 360 !== 0 });
	const pct = (minutes: number) => `${(minutes / DAY) * 100}%`;

	/** Timed automations the hub can't run (`problem`). */
	const stopped = $derived(
		ruleList.filter(
			(r) => r.enabled && r.problem && (r.trigger.type === 'time' || r.trigger.type === 'once')
		)
	);

	/** Whether an automation switches devices on (directly or with a scene), off, or both. */
	function switches(rule: Rule): (boolean | undefined)[] {
		return rule.actions.flatMap((a) => {
			if (a.type === 'scene')
				return (lists.scenes.find((s) => s.id === a.scene)?.members ?? []).map((m) => m.on);
			if (a.type === 'unknown') return [];
			const p = presetOf(a)?.id;
			return [p === 'off' ? false : p === 'on' || p === 'level' ? true : undefined];
		});
	}
	/** Each automation's label: its name, what it does, and `on` when it switches all its devices
	 *  on or all off. */
	const labels = $derived(
		new Map(
			ruleList.map((rule) => {
				const on = [...new Set(switches(rule))];
				return [
					rule.id,
					{
						name: name(rule),
						text: rule.actions.map((a) => actionText(a, lists)).join(', '),
						on: on.length === 1 ? on[0] : undefined
					}
				];
			})
		)
	);

	const DAY_NAMES = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
	/** A run on a day's graph, `at` minutes from midnight. */
	type Mark = { at: number; head: string; text: string; on?: boolean; past: boolean; rule: Rule };
	// The next 7 days, today first.
	const days = $derived.by(() => {
		if (!clock) return [];
		const week = [0, 1, 2, 3, 4, 5, 6].map((d) => ({
			d,
			label: d === 0 ? 'Today' : d === 1 ? 'Tomorrow' : DAY_NAMES[weekdayIn(clock, d)],
			events: [] as Mark[]
		}));
		for (const run of runs(ruleList, clock, -clock.minute - 1, 7 * DAY - clock.minute - 1)) {
			const l = labels.get(run.rule.id)!;
			week[run.day].events.push({
				at: run.minute,
				head: `${timeText(run.minute)} ${l.name}`,
				text: l.text,
				on: l.on,
				past: run.in <= 0,
				rule: run.rule
			});
		}
		return week;
	});
	/** Calendar rows: each event's label sits beside its mark, right of it or, near the end of the
	 *  graph, left of it; an event goes in the first row where it doesn't cover another one.
	 *  Rows fit the label's two lines and a finger; `char` is the label's px per character. */
	const fit = { row: 40, char: 6.2, gap: 10 };
	function layout(events: Mark[], width: number) {
		const ends: number[] = [];
		const placed = events.map((m) => {
			const x = (m.at / DAY) * width;
			const w = Math.min(width, 12 + Math.max(m.head.length, m.text.length) * fit.char);
			const left = x + w > width ? x - w : x;
			let row = ends.findIndex((end) => end <= left);
			if (row < 0) row = ends.push(0) - 1;
			ends[row] = left + w + fit.gap;
			return { m, row, flip: left < x };
		});
		return { placed, height: Math.max(1, ends.length) * fit.row + 4 };
	}
	const mark = (on?: boolean) => (on === undefined ? 'bg-fg/70' : on ? 'bg-accent' : 'bg-muted/60');

	function onsaved(text: string) {
		saved = text;
		void rules.refresh();
	}
</script>

<!-- Hour labels under a graph. -->
{#snippet axis()}
	<div class="relative h-4 text-xs text-muted tabular-nums" aria-hidden="true">
		{#each TICKS as t (t.at)}
			<span
				class={['absolute top-0 -translate-x-1/2', t.minor && 'max-sm:hidden']}
				style:left={pct(t.at)}>{timeText(t.h * 60)}</span
			>
		{/each}
	</div>
{/snippet}

<!-- A day's runs, labelled in rows; `today` tints it and marks the hub's time. -->
{#snippet graph(events: Mark[], today: boolean)}
	{@const { placed, height } = layout(events, graphWidth)}
	<div
		class={[
			'relative rounded-md border border-border',
			today ? 'bg-accent-soft/40' : 'bg-surface-2/60'
		]}
		style:height="{height + 2}px"
	>
		{#each TICKS as t (t.at)}
			<span
				class={['absolute inset-y-0 w-px bg-border/60', t.minor && 'max-sm:hidden']}
				style:left={pct(t.at)}
				aria-hidden="true"
			></span>
		{/each}
		{#if today}
			<span
				class="pointer-events-none absolute -inset-y-px w-0.5 -translate-x-1/2 rounded-full bg-err"
				style:left={pct(clock!.minute)}
				title="Now {timeText(clock!.minute)}"
				aria-hidden="true"
			></span>
		{/if}
		{#each placed as { m, row, flip }, i (i)}
			<button
				type="button"
				class={[
					'group absolute flex max-w-full cursor-pointer gap-1.5 text-left text-xs',
					flip && 'flex-row-reverse text-right',
					m.past && 'opacity-60'
				]}
				style:left={flip ? undefined : pct(m.at)}
				style:right={flip ? pct(DAY - m.at) : undefined}
				style:top="{2 + row * fit.row}px"
				style:height="{fit.row - 4}px"
				title="{m.head} – {m.text}"
				onclick={() => (dialog = { rule: m.rule })}
			>
				<span class={['w-1 shrink-0 rounded-sm', mark(m.on)]}></span>
				<span class="grid min-w-0 content-center">
					<span class="truncate font-semibold tabular-nums group-hover:underline">{m.head}</span>
					<span class="truncate text-muted">{m.text}</span>
				</span>
			</button>
		{/each}
	</div>
{/snippet}

{#snippet legend()}
	<span class="flex items-center gap-1"><span class="h-3 w-1 rounded-sm bg-accent"></span>on</span>
	<span class="flex items-center gap-1"
		><span class="h-3 w-1 rounded-sm bg-muted/60"></span>off</span
	>
	<span class="flex items-center gap-1"><span class="h-3 w-1 rounded-sm bg-fg/70"></span>other</span
	>
{/snippet}

{#if rules.current && nodes.current}
	{#if !clock}
		<Notice tone="warn">The hub’s clock is not set yet – timed automations start once it is.</Notice
		>
	{:else}
		<div class="grid gap-5" bind:clientWidth={graphWidth}>
			{#each stopped as rule (rule.id)}
				<Notice tone="warn">Not running: {name(rule)} – {rule.problem}</Notice>
			{/each}

			{#each days as w (w.d)}
				<section class="grid gap-1.5" aria-label="{w.label}: {w.events.length} runs">
					<h3 class={['m-0 text-sm', w.d === 0 ? 'font-bold' : 'font-semibold']}>{w.label}</h3>
					{@render graph(w.events, w.d === 0)}
					{@render axis()}
				</section>
			{/each}
			<p class="m-0 flex flex-wrap items-center gap-x-3 gap-y-1 text-xs text-muted">
				Tap a run to edit its automation:
				{@render legend()}
			</p>
		</div>
	{/if}
	{#if saved && !dialog}<div class="mt-3"><Notice tone="ok">{saved}</Notice></div>{/if}
{:else if rules.error || nodes.error}
	<p class="text-sm text-err">{rules.error ?? nodes.error}</p>
{/if}

{#if dialog}
	<AutomationDialog
		rule={dialog.rule}
		{lists}
		now={rules.current?.clock.now}
		onclose={() => (dialog = undefined)}
		{onsaved}
	/>
{/if}
