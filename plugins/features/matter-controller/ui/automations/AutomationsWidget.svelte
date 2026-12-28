<!--
  Automations the account may see (its own and those shared with it), run by the hub
  (espm_automations.cpp): a time (repeating or once), a button of a Matter switch or a sensor
  value controls devices or scenes. Without a kind (`?kind=<slug>`, or the `kind` prop) the page
  shows a tile per kind and the next timed runs (AutomationsOverview); with one, its list, a card
  per tag (buttons: per device whose button starts them). `?view=week` shows the timed ones as the
  coming week (UpcomingView), opened from the overview's Upcoming row. A row is kept to its name
  and what it does; the rest (last run) is in AutomationDialog, opened by a tap on it, where it is
  made, edited and run.
  Only what the account may control is offered. A plain widget: it draws its own cards (Card); the "+" (AddMenu, the same on every
  page of the controller) goes into the page header, without one (a preview) above the cards.
-->
<script lang="ts">
	import { api, Badge, Card, errorText, Notice, pageHeader, route, Toggle } from '#sdk/device-ui';
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import Users from '@lucide/svelte/icons/users';
	import AddMenu from '../AddMenu.svelte';
	import { allowed, EDIT, isShared } from '../access';
	import AutomationDialog from './AutomationDialog.svelte';
	import AutomationsOverview from './AutomationsOverview.svelte';
	import UpcomingView from './UpcomingView.svelte';
	import { AutomationData } from './data.svelte';
	import { allTags } from '../matter';
	import type { Action, Rule } from '../automations';
	import {
		CLOCK_UNSET,
		KINDS,
		actionText,
		hasTargets,
		kindOf,
		missingFor,
		whenText,
		type Kind
	} from './describe';
	import { hubClock } from './schedule';

	let { kind: fixed }: { kind?: Kind } = $props();

	/** The week view of the timed ones, from the overview. */
	const week = $derived(!fixed && route.query.get('view') === 'week');
	/** The kind's list, or none: the overview. The week view lists the timed ones. */
	const kind = $derived(
		fixed ?? (week ? 'timed' : KINDS.find((k) => k.slug === route.query.get('kind'))?.id)
	);
	const listHref = $derived(`#${route.path}`);
	const weekHref = $derived(`#${route.path}?view=week`);
	const kindHref = (k: Kind) => `#${route.path}?kind=${KINDS.find((d) => d.id === k)!.slug}`;

	const data = new AutomationData();
	const { rules, nodes } = data;
	const lists = $derived(data.lists);

	/** The edited automation (new ones come from the "+"). */
	let editing = $state<Rule>();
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

	/** Something added with the "+": an automation says so, scenes and devices are listed too. */
	function added(text?: string) {
		if (text) saved(text);
		void data.scenes.refresh();
		void data.nodes.refresh();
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

	// The list: grouped by tag, sorted by time.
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
	const tags = $derived(allTags(ruleList));
	const groups = $derived.by(() => {
		const shown = ruleList
			.slice()
			.sort(
				(a, b) =>
					sortKey(a) - sortKey(b) || when(a).localeCompare(when(b)) || a.name.localeCompare(b.name)
			);
		if (kind === 'button') return byDevice(shown);
		if (!tags.length)
			return shown.length ? [{ key: 'all', title: kindDef.title, rules: shown }] : [];
		/** One with several tags shows in each of their groups. */
		const groups: { key: string; title: string; rules: Rule[] }[] = [
			...tags.map((tag) => ({
				key: `tag:${tag}`,
				title: tag,
				rules: shown.filter((r) => r.tags?.includes(tag))
			})),
			{ key: 'untagged', title: 'No tag', rules: shown.filter((r) => !r.tags?.length) }
		];
		return groups.filter((g) => g.rules.length);
	});
	/** Button automations: a group per device whose button starts them, by name. */
	function byDevice(shown: Rule[]) {
		const groups: { key: string; title: string; rules: Rule[] }[] = [];
		for (const r of shown) {
			if (r.trigger.type !== 'button') continue;
			const key = `node:${r.trigger.node}`;
			let g = groups.find((x) => x.key === key);
			if (!g) {
				const node = r.trigger.node;
				const name = lists.buttons.find((b) => b.node.id === node)?.node.name;
				groups.push((g = { key, title: name ?? `Device ${node}`, rules: [] }));
			}
			g.rules.push(r);
		}
		return groups.sort((a, b) => a.title.localeCompare(b.title));
	}

	const targets = $derived(hasTargets(lists));
	const missing = $derived(kind && missingFor(lists, kind));
	/** Something to control, and for buttons and sensors something to start them. */
	const canControl = $derived(targets && !missing);
	const kindDef = $derived(KINDS.find((k) => k.id === kind) ?? KINDS[0]);

	/** No page header (a preview): the "+" goes above the cards. */
	const inHeader = pageHeader(add);
</script>

{#snippet add()}
	<AddMenu automations onchanged={added} />
{/snippet}

{#snippet ruleRow(rule: Rule)}
	<li class="flex items-center gap-3 py-2">
		{#if allowed(rule.access, EDIT)}
			<Toggle
				checked={rule.enabled}
				label="Enabled"
				disabled={busy}
				onchange={(on) => setEnabled(rule, on)}
			/>
		{/if}
		<button
			type="button"
			class={[
				'group grid min-w-0 flex-1 cursor-pointer text-left text-sm',
				!rule.enabled && 'text-muted'
			]}
			onclick={() => (editing = rule)}
		>
			<span class="flex min-w-0 items-center gap-1.5">
				<span class="truncate font-semibold group-hover:underline">{rule.name || when(rule)}</span>
				{#if !rule.enabled && !allowed(rule.access, EDIT)}
					<Badge class="py-px text-xs">Off</Badge>
				{/if}
			</span>
			<span class="truncate text-xs text-muted">
				{#if rule.name}{when(rule)} →{:else}→{/if}
				{rule.actions.map(then).join(', ')}
			</span>
			{#if failing(rule)}
				<span class="truncate text-xs text-warn">Not running: {rule.problem}</span>
			{/if}
		</button>
		{#if !rule.mine}<Badge>{rule.owner}</Badge>{:else if isShared(rule.share)}<Users
				size={14}
				class="shrink-0 text-muted"
				aria-label="Shared"
			/>{/if}
	</li>
{/snippet}

{#snippet back()}
	{#if !fixed}
		<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
		<a
			href={listHref}
			class="-ml-1 flex w-fit items-center gap-1 rounded text-sm font-medium text-muted no-underline hover:text-fg"
		>
			<ChevronLeft size={16} /> Automations
		</a>
		<!-- eslint-enable svelte/no-navigation-without-resolve -->
	{/if}
{/snippet}

{#if rules.current && nodes.current && week}
	<div class="grid gap-4">
		{@render back()}
		<h2 class="m-0 text-lg font-semibold">Week view</h2>
		{#if !rules.current.clock.synced}<Notice tone="warn">{CLOCK_UNSET}</Notice>{/if}
		{#if status && !editing}<Notice tone={status.tone}>{status.text}</Notice>{/if}
		{#if !ruleList.length}
			<Card title="Coming week" wide>
				<p class="m-0 text-sm text-muted">No timed automations yet.</p>
			</Card>
		{:else if clock}
			<Card title="Coming week" wide>
				<UpcomingView rules={ruleList} {lists} {clock} onedit={(rule) => (editing = rule)} />
			</Card>
		{/if}
	</div>
{:else if rules.current && nodes.current && !kind}
	<div class="grid gap-4">
		{#if !inHeader}<div class="flex justify-end">{@render add()}</div>{/if}
		{#if status && !editing}<Notice tone={status.tone}>{status.text}</Notice>{/if}
		<AutomationsOverview
			rules={rules.current.rules}
			{lists}
			clock={rules.current.clock}
			{kindHref}
			{weekHref}
			onedit={(rule) => (editing = rule)}
		/>
	</div>
{:else if rules.current && nodes.current}
	<div class="grid gap-4">
		{@render back()}
		<h2 class="m-0 text-lg font-semibold">{kindDef.plural}</h2>
		<!-- Above the cards: the hub's unset clock, adding. -->
		{#if (timed && !rules.current.clock.synced) || !inHeader}
			<div class="flex flex-wrap items-center justify-end gap-x-3 gap-y-2">
				{#if timed && !rules.current.clock.synced}
					<div class="flex-1">
						<Notice tone="warn">{CLOCK_UNSET}</Notice>
					</div>
				{/if}
				{#if !inHeader}{@render add()}{/if}
			</div>
		{/if}
		{#if status && !editing}<Notice tone={status.tone}>{status.text}</Notice>{/if}

		<div class="grid items-start gap-4 sm:grid-cols-2">
			{#if ruleList.length}
				{#each groups as group (group.key)}
					{#snippet actions()}
						<Toggle
							checked={group.rules.every((r) => r.enabled)}
							label="All of {group.title} enabled"
							disabled={busy}
							onchange={(on) => setAllEnabled(group.rules, on)}
						/>
					{/snippet}
					<Card
						title={group.title}
						actions={(tags.length || kind === 'button') &&
						group.rules.some((r) => allowed(r.access, EDIT))
							? actions
							: undefined}
					>
						<ul class="m-0 grid list-none divide-y divide-border p-0">
							{#each group.rules as rule (rule.id)}{@render ruleRow(rule)}{/each}
						</ul>
					</Card>
				{/each}
			{:else}
				<Card title={kindDef.title} wide>
					<p class="m-0 text-sm text-muted">
						{#if canControl}No {kindDef.title.toLowerCase()} automations yet.
						{:else if targets}{missing}
						{:else}There are no devices you may control yet.{/if}
					</p>
				</Card>
			{/if}
		</div>
	</div>
{:else if rules.error || nodes.error}
	<p class="text-sm text-err">{rules.error ?? nodes.error}</p>
{/if}

{#if editing}
	<AutomationDialog
		rule={editing}
		{lists}
		knownTags={tags}
		now={rules.current?.clock.now}
		onclose={() => (editing = undefined)}
		onsaved={saved}
		onran={() => void rules.refresh()}
	/>
{/if}
