<!--
  Automations of the account (admins: everyone's), run by the hub (espm_automations.cpp): a time
  (repeating or once), a button of a Matter switch or a sensor value controls devices or scenes.
  One kind per list (a tab each); timed ones also show as the coming week (UpcomingView). Made and
  edited in AutomationDialog. Only what the account may use is offered.
-->
<script lang="ts">
	import Plus from '@lucide/svelte/icons/plus';
	import {
		api,
		Badge,
		Button,
		errorText,
		Input,
		Notice,
		Segmented,
		Stored,
		Toggle
	} from '#sdk/device-ui';
	import AutomationDialog from './AutomationDialog.svelte';
	import UpcomingView from './UpcomingView.svelte';
	import { AutomationData } from './data.svelte';
	import { allTags } from './matter';
	import { WEEKDAYS, agoText, timeText, type Action, type Rule } from './automations';
	import { KINDS, actionText, kindOf, whenText, type Kind } from './describe';
	import { hubClock } from './schedule';

	let { kind }: { kind: Kind } = $props();

	const VIEWS = [
		{ value: 'list', label: 'List' },
		{ value: 'upcoming', label: 'Upcoming' }
	];
	const view = new Stored('espm.automations.view', 'list', (v) => v === 'upcoming');

	const data = new AutomationData();
	const { rules, nodes } = data;
	const lists = $derived(data.lists);

	/** The open dialog: for a new automation (with these tags), or the edited one. */
	let dialog = $state<{ rule?: Rule; tags?: string[] }>();
	let busy = $state(false);
	let status = $state<{ tone: 'ok' | 'err'; text: string }>();

	async function run(fn: () => Promise<unknown>) {
		busy = true;
		status = undefined;
		try {
			await fn();
			await rules.refresh();
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
		} finally {
			busy = false;
		}
	}

	function saved(text: string) {
		status = { tone: 'ok', text };
		void rules.refresh();
	}

	const setEnabled = (rule: Rule, enabled: boolean) =>
		run(() =>
			api(`/api/v1/controller/automations/${rule.id}`, { method: 'PUT', body: { enabled } })
		);

	const setAllEnabled = (list: Rule[], enabled: boolean) =>
		run(() =>
			api('/api/v1/controller/automations', {
				method: 'PUT',
				body: { ids: list.map((r) => r.id), enabled }
			})
		);

	/** A one-off counts down only while enabled. */
	const when = (rule: Rule) =>
		whenText(rule.trigger, lists, rule.enabled ? rules.current?.clock.now : undefined);
	const then = (a: Action) => actionText(a, lists);

	// The list: grouped by tag, sorted by time, narrowed by search.
	let query = $state('');
	const ruleList = $derived((rules.current?.rules ?? []).filter((r) => kindOf(r.trigger) === kind));
	const timed = $derived(kind === 'timed');
	const clock = $derived(hubClock(rules.current?.clock));
	const failing = (rule: Rule) => rule.enabled && !!rule.problem;
	const sortKey = (rule: Rule) => {
		const t = rule.trigger;
		if (t.type === 'time') return t.minute;
		if (t.type === 'once') return t.at;
		return 0;
	};
	const matches = (rule: Rule, q: string) =>
		[rule.name, when(rule), ...rule.actions.map(then), rule.owner, ...(rule.tags ?? [])].some((s) =>
			s.toLowerCase().includes(q)
		);
	const tags = $derived(allTags(ruleList));
	const groups = $derived.by(() => {
		const q = query.trim().toLowerCase();
		const shown = ruleList
			.filter((r) => !q || matches(r, q))
			.sort(
				(a, b) =>
					sortKey(a) - sortKey(b) || when(a).localeCompare(when(b)) || a.name.localeCompare(b.name)
			);
		if (!tags.length) return shown.length ? [{ key: 'all', title: '', rules: shown }] : [];
		/** One with several tags shows in each of their groups. */
		const groups: { key: string; title: string; tag?: string; rules: Rule[] }[] = [
			...tags.map((tag) => ({
				key: `tag:${tag}`,
				title: tag,
				tag,
				rules: shown.filter((r) => r.tags?.includes(tag))
			})),
			{ key: 'untagged', title: 'No tag', rules: shown.filter((r) => !r.tags?.length) }
		];
		return groups.filter((g) => g.rules.length);
	});

	const hasTargets = $derived(lists.targets.length > 0 || lists.scenes.length > 0);
	/** For buttons and sensors: what to pair first to start one. */
	const missing = $derived(
		kind === 'button' && !lists.buttons.length
			? 'Pair a switch or remote (a device with buttons) first.'
			: kind === 'value' && !lists.sensors.length
				? 'Pair a sensor first.'
				: undefined
	);
	/** Something to control, and for buttons and sensors something to start them: they can be added. */
	const canControl = $derived(hasTargets && !missing);
	const kindDef = $derived(KINDS.find((k) => k.id === kind)!);
	const full = $derived((rules.current?.rules.length ?? 0) >= (rules.current?.max ?? 0));

	const clockText = $derived.by(() => {
		const c = rules.current?.clock;
		if (!c?.synced || c.minute === undefined || c.weekday === undefined) return undefined;
		return `${WEEKDAYS[c.weekday]} ${timeText(c.minute)} ${c.zone ?? ''}`.trim();
	});
</script>

{#if rules.current && nodes.current}
	<div class="mb-3 flex flex-wrap items-center gap-2">
		{#if !timed}
			<p class="m-0 flex-1 text-xs text-muted">{(hasTargets && missing) || kindDef.text}</p>
		{:else if rules.current.clock.synced}
			<p class="m-0 flex-1 text-xs text-muted">Hub time: {clockText}</p>
		{:else}
			<div class="flex-1">
				<Notice tone="warn"
					>The hub’s clock is not set yet – timed automations start once it is.</Notice
				>
			</div>
		{/if}
		{#if timed && clock}
			<Segmented label="View" size="sm" options={VIEWS} bind:value={view.value} />
		{/if}
		{#if hasTargets}
			<Button variant="primary" disabled={full || !!missing} onclick={() => (dialog = {})}
				><Plus size={16} /> Add automation</Button
			>
		{/if}
	</div>

	{#if timed && clock && view.value === 'upcoming'}
		<UpcomingView rules={ruleList} {lists} {clock} onedit={(rule) => (dialog = { rule })} />
	{:else if ruleList.length}
		{#if ruleList.length > 4}
			<div class="mb-3 flex flex-wrap items-center gap-2">
				<div class="min-w-48 flex-1">
					<Input
						type="search"
						placeholder="Search name, tag, device or scene…"
						aria-label="Search automations"
						bind:value={query}
					/>
				</div>
			</div>
		{/if}
		{#each groups as group (group.key)}
			<section class="mb-3 grid gap-1.5 last:mb-0">
				{#if group.title}
					{@const allOn = group.rules.every((r) => r.enabled)}
					<header class="flex items-center gap-2">
						<h3 class="m-0 flex-1 text-xs font-semibold tracking-wide text-muted uppercase">
							{group.title} <span class="font-normal">{group.rules.length}</span>
						</h3>
						{#if group.tag && canControl && !full}
							<Button
								size="sm"
								variant="ghost"
								disabled={busy}
								aria-label="Add automation to {group.title}"
								onclick={() => (dialog = { tags: [group.tag!] })}><Plus size={14} /> Add</Button
							>
						{/if}
						<span class="text-xs text-muted">All</span>
						<Toggle
							checked={allOn}
							label="All of {group.title} enabled"
							disabled={busy}
							onchange={(on) => setAllEnabled(group.rules, on)}
						/>
					</header>
				{/if}
				<ul class="grid gap-1.5">
					{#each group.rules as rule (rule.id)}
						<li
							class="flex items-center gap-3 rounded-lg border border-border bg-surface-2/50 px-3 py-2"
						>
							<Toggle
								checked={rule.enabled}
								label="Enabled"
								disabled={busy}
								onchange={(on) => setEnabled(rule, on)}
							/>
							<div class="grid min-w-0 flex-1 gap-0.5 text-sm" class:text-muted={!rule.enabled}>
								<span class="flex min-w-0 flex-wrap items-center gap-1.5">
									<span class="truncate font-semibold">{rule.name || when(rule)}</span>
									{#each (rule.tags ?? []).filter((t) => t !== group.tag) as tag (tag)}
										<Badge tone="accent" class="py-px text-xs">{tag}</Badge>
									{/each}
								</span>
								<span class="text-xs text-muted">
									{#if rule.name}{when(rule)} →{:else}→{/if}
									{rule.actions.map(then).join(', ')}
								</span>
								{#if failing(rule)}
									<span class="text-xs text-warn">Not running: {rule.problem}</span>
								{/if}
								<span class="text-xs text-muted">
									Last run: {rule.lastRun
										? agoText(rule.lastRun, rules.current?.clock.now)
										: 'never'}
								</span>
							</div>
							{#if !rule.mine}<Badge>{rule.owner}</Badge>{/if}
							<Button size="sm" variant="ghost" disabled={busy} onclick={() => (dialog = { rule })}
								>Edit</Button
							>
						</li>
					{/each}
				</ul>
			</section>
		{:else}
			<p class="text-sm text-muted">No automation matches.</p>
		{/each}
	{:else if canControl}
		<p class="text-sm text-muted">No {kindDef.title.toLowerCase()} automations yet.</p>
	{:else if hasTargets}
		<p class="text-sm text-muted">{missing}</p>
	{:else}
		<p class="text-sm text-muted">There are no devices you may control yet.</p>
	{/if}
	{#if status && !dialog}<div class="mt-3">
			<Notice tone={status.tone}>{status.text}</Notice>
		</div>{/if}
{:else if rules.error || nodes.error}
	<p class="text-sm text-err">{rules.error ?? nodes.error}</p>
{/if}

{#if dialog}
	<AutomationDialog
		rule={dialog.rule}
		tags={dialog.tags}
		{kind}
		{lists}
		knownTags={tags}
		now={rules.current?.clock.now}
		onclose={() => (dialog = undefined)}
		onsaved={saved}
	/>
{/if}
