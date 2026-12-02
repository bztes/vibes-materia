<!--
  Automations of the account (admins: everyone's), run by the hub (espm_automations.cpp): a button
  of a Matter switch, a time of day, a one-off time or a sensor value controls devices or scenes.
  Made and edited in AutomationDialog. Only what the account may use is offered.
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
		Poll,
		Select,
		Toggle
	} from '#sdk/device-ui';
	import AutomationDialog from './AutomationDialog.svelte';
	import { CLUSTER, allTags, type Node } from './matter';
	import { sensors } from './watches';
	import {
		WEEKDAYS,
		agoText,
		controllables,
		endpointsWith,
		timeText,
		type Action,
		type Clock,
		type Rule,
		type Scene
	} from './automations';
	import { KINDS, actionText, whenText, type Kind, type Lists } from './describe';

	const rules = new Poll<{ rules: Rule[]; clock: Clock; max: number }>(
		'/api/v1/controller/automations',
		30000
	);
	const nodes = new Poll<{ nodes: Node[] }>('/api/v1/controller/nodes', 30000);
	const scenes = new Poll<{ scenes: Scene[] }>('/api/v1/controller/scenes', 30000);

	const all = $derived(nodes.current?.nodes ?? []);
	const lists: Lists = $derived({
		buttons: endpointsWith(all, CLUSTER.switch, 'button'),
		targets: controllables(all),
		sensors: sensors(all),
		scenes: scenes.current?.scenes ?? []
	});
	const targets = $derived(lists.targets);
	const sceneList = $derived(lists.scenes);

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

	// The list: grouped by tag, sorted by kind and time, narrowed by search and kind.
	let query = $state('');
	let shownKind = $state<Kind | 'all' | 'problem'>('all');
	const ruleList = $derived(rules.current?.rules ?? []);
	const kindOf = (rule: Rule) => (rule.trigger.type === 'unknown' ? undefined : rule.trigger.type);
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
	const filterOptions = $derived([
		{ value: 'all', label: `All kinds (${ruleList.length})` },
		...KINDS.map((k) => ({ ...k, n: ruleList.filter((r) => kindOf(r) === k.id).length }))
			.filter((k) => k.n)
			.map((k) => ({ value: k.id, label: `${k.title} (${k.n})` })),
		...(ruleList.some(failing)
			? [{ value: 'problem', label: `Not running (${ruleList.filter(failing).length})` }]
			: [])
	]);
	/** The picked filter, or all when it has nothing left. */
	const only = $derived(
		filterOptions.length > 2 && filterOptions.some((o) => o.value === shownKind) ? shownKind : 'all'
	);
	const tags = $derived(allTags(ruleList));
	const kindDef = (rule: Rule) => KINDS.find((k) => k.id === kindOf(rule));
	/** Unknown kinds last. */
	const kindRank = (rule: Rule) => {
		const i = KINDS.findIndex((k) => k.id === kindOf(rule));
		return i < 0 ? KINDS.length : i;
	};
	const groups = $derived.by(() => {
		const q = query.trim().toLowerCase();
		const shown = ruleList
			.filter(
				(r) =>
					(only === 'all' || (only === 'problem' ? failing(r) : kindOf(r) === only)) &&
					(!q || matches(r, q))
			)
			.sort(
				(a, b) =>
					kindRank(a) - kindRank(b) ||
					sortKey(a) - sortKey(b) ||
					when(a).localeCompare(when(b)) ||
					a.name.localeCompare(b.name)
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

	/** Something to control: automations can be added. */
	const canControl = $derived(targets.length > 0 || sceneList.length > 0);
	const full = $derived((rules.current?.rules.length ?? 0) >= (rules.current?.max ?? 0));

	const clockText = $derived.by(() => {
		const c = rules.current?.clock;
		if (!c?.synced || c.minute === undefined || c.weekday === undefined) return undefined;
		return `${WEEKDAYS[c.weekday]} ${timeText(c.minute)} ${c.zone ?? ''}`.trim();
	});
</script>

{#if rules.current && nodes.current}
	<div class="mb-3 flex flex-wrap items-center gap-2">
		{#if rules.current.clock.synced}
			<p class="m-0 flex-1 text-xs text-muted">Hub time: {clockText}</p>
		{:else}
			<div class="flex-1">
				<Notice tone="warn"
					>The hub’s clock is not set yet – timed automations start once it is.</Notice
				>
			</div>
		{/if}
		{#if canControl}
			<Button variant="primary" class="ml-auto" disabled={full} onclick={() => (dialog = {})}
				><Plus size={16} /> Add automation</Button
			>
		{/if}
	</div>

	{#if ruleList.length}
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
				{#if filterOptions.length > 2}
					<div class="w-48">
						<Select
							aria-label="Show"
							value={only}
							groups={[{ label: '', options: filterOptions }]}
							onchange={({ currentTarget: { value: v } }) => (shownKind = v as typeof shownKind)}
						/>
					</div>
				{/if}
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
						{@const kind = kindDef(rule)}
						<li
							class="flex items-center gap-3 rounded-lg border border-border bg-surface-2/50 px-3 py-2"
						>
							<Toggle
								checked={rule.enabled}
								label="Enabled"
								disabled={busy}
								onchange={(on) => setEnabled(rule, on)}
							/>
							<span
								class="grid size-8 shrink-0 place-items-center rounded-full bg-accent-soft text-accent"
								class:opacity-50={!rule.enabled}
								title={kind?.title ?? 'Unknown trigger'}
							>
								{#if kind}<kind.icon size={16} aria-label={kind.title} />{:else}?{/if}
							</span>
							<div class="grid min-w-0 flex-1 gap-0.5 text-sm" class:text-muted={!rule.enabled}>
								<span class="flex min-w-0 flex-wrap items-center gap-1.5">
									<span class="truncate font-semibold">{rule.name || when(rule)}</span>
									{#each (rule.tags ?? []).filter((t) => t !== group.tag) as tag (tag)}
										<Badge tone="accent" class="py-px text-[0.6875rem]">{tag}</Badge>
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
	{:else if targets.length || sceneList.length}
		<p class="text-sm text-muted">No automations yet.</p>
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
		{lists}
		knownTags={tags}
		now={rules.current?.clock.now}
		onclose={() => (dialog = undefined)}
		onsaved={saved}
	/>
{/if}
