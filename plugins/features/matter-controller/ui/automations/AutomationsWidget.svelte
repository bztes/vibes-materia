<!--
  Automations the account may see (its own and those shared with it), run by the hub
  (espm_automations.cpp): a time (repeating or once), a button of a Matter switch or a sensor
  value controls devices or scenes. Without a kind (`?kind=<slug>`, or the `kind` prop) the page
  shows a tile per kind and the next timed runs (AutomationsOverview); with one, its list, a card
  per tag (buttons: per device whose button starts them); timed ones also show as the coming week (UpcomingView, its own card). Made and edited
  in AutomationDialog.
  Only what the account may control is offered. A plain widget: it draws its own cards (Card); the "+" (AddMenu, the same on every
  page of the controller) goes into the page header, without one (a preview) above the cards.
-->
<script lang="ts">
	import {
		api,
		Badge,
		Button,
		Card,
		errorText,
		Input,
		Notice,
		pageHeader,
		route,
		Toggle
	} from '#sdk/device-ui';
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import Users from '@lucide/svelte/icons/users';
	import AddMenu from '../AddMenu.svelte';
	import { allowed, EDIT, isShared, RUN } from '../access';
	import AutomationDialog from './AutomationDialog.svelte';
	import AutomationsOverview from './AutomationsOverview.svelte';
	import UpcomingView from './UpcomingView.svelte';
	import { AutomationData } from './data.svelte';
	import { allTags } from '../matter';
	import { agoText, type Action, type Rule } from '../automations';
	import {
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

	/** The kind's list, or none: the overview. */
	const kind = $derived(fixed ?? KINDS.find((k) => k.slug === route.query.get('kind'))?.id);
	const listHref = $derived(`#${route.path}`);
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

	/** Its actions once now, as if triggered. */
	const runNow = (rule: Rule) =>
		run(async () => {
			await api(`/api/v1/controller/automations/${rule.id}/run`, { method: 'POST' });
			status = { tone: 'ok', text: `${rule.name || 'Automation'} ran.` };
		});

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
		[rule.name, when(rule), ...rule.actions.map(then), rule.owner ?? '', ...(rule.tags ?? [])].some(
			(s) => s.toLowerCase().includes(q)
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
		if (kind === 'button') return byDevice(shown);
		if (!tags.length)
			return shown.length ? [{ key: 'all', title: kindDef.title, rules: shown }] : [];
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
	/** Button automations: a group per device whose button starts them, by name. */
	function byDevice(shown: Rule[]) {
		const groups: { key: string; title: string; tag?: string; rules: Rule[] }[] = [];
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

{#snippet ruleRow(rule: Rule, tag?: string)}
	<li class="flex items-center gap-3 rounded-lg border border-border bg-surface-2/50 px-3 py-2">
		{#if allowed(rule.access, EDIT)}
			<Toggle
				checked={rule.enabled}
				label="Enabled"
				disabled={busy}
				onchange={(on) => setEnabled(rule, on)}
			/>
		{/if}
		<div class="grid min-w-0 flex-1 gap-0.5 text-sm" class:text-muted={!rule.enabled}>
			<span class="flex min-w-0 flex-wrap items-center gap-1.5">
				<span class="truncate font-semibold">{rule.name || when(rule)}</span>
				{#if !rule.enabled && !allowed(rule.access, EDIT)}
					<Badge class="py-px text-xs">Off</Badge>
				{/if}
				{#each (rule.tags ?? []).filter((t) => t !== tag) as t (t)}
					<Badge tone="accent" class="py-px text-xs">{t}</Badge>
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
				Last run: {rule.lastRun ? agoText(rule.lastRun, rules.current?.clock.now) : 'never'}
			</span>
		</div>
		{#if !rule.mine}<Badge>{rule.owner}</Badge>{:else if isShared(rule.share)}<Users
				size={14}
				class="shrink-0 text-muted"
				aria-label="Shared"
			/>{/if}
		{#if allowed(rule.access, RUN)}
			<Button size="sm" variant="ghost" disabled={busy} onclick={() => runNow(rule)}>Run</Button>
		{/if}
		<Button size="sm" variant="ghost" disabled={busy} onclick={() => (editing = rule)}
			>{allowed(rule.access, EDIT) ? 'Edit' : 'View'}</Button
		>
	</li>
{/snippet}

{#if rules.current && nodes.current && !kind}
	<div class="grid gap-4">
		{#if !inHeader}<div class="flex justify-end">{@render add()}</div>{/if}
		{#if status && !editing}<Notice tone={status.tone}>{status.text}</Notice>{/if}
		<AutomationsOverview
			rules={rules.current.rules}
			{lists}
			clock={rules.current.clock}
			{kindHref}
			onedit={(rule) => (editing = rule)}
		/>
	</div>
{:else if rules.current && nodes.current}
	<div class="grid gap-4">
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
		<h2 class="m-0 text-lg font-semibold">{kindDef.plural}</h2>
		<!-- Above the cards: the hub's unset clock, search, adding. -->
		{#if (timed && !rules.current.clock.synced) || ruleList.length > 4 || !inHeader}
			<div class="flex flex-wrap items-center justify-end gap-x-3 gap-y-2">
				{#if timed && !rules.current.clock.synced}
					<div class="flex-1">
						<Notice tone="warn"
							>The hub’s clock is not set yet – timed automations start once it is.</Notice
						>
					</div>
				{/if}
				{#if ruleList.length > 4}
					<div class="w-full sm:w-64">
						<Input
							type="search"
							placeholder="Search name, tag, device or scene…"
							aria-label="Search automations"
							bind:value={query}
						/>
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
						<ul class="m-0 grid list-none gap-1.5 p-0">
							{#each group.rules as rule (rule.id)}{@render ruleRow(rule, group.tag)}{/each}
						</ul>
					</Card>
				{:else}
					<Card title={kindDef.title}>
						<p class="m-0 text-sm text-muted">No automation matches.</p>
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

			{#if timed && clock && ruleList.length}
				<Card title="Upcoming" wide>
					<UpcomingView rules={ruleList} {lists} {clock} onedit={(rule) => (editing = rule)} />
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
	/>
{/if}
