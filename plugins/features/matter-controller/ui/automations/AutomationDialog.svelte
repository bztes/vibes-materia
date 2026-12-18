<!--
  Makes or edits an automation of one kind (its tab's): the name and tags in a card of their own,
  what starts it (TimedTrigger, ButtonTrigger, SensorTrigger), then the actions. Only what the
  account may use is offered. Up to `MAX_ACTIONS` actions run in order. An existing one the account
  may run has a Run button in the header: its actions once now, the dialog stays open (`onran`).
  An existing one also says when it last ran and, if the hub can't run it, why.
-->
<script lang="ts">
	import Play from '@lucide/svelte/icons/play';
	import Plus from '@lucide/svelte/icons/plus';
	import {
		api,
		Button,
		ConfirmDialog,
		Dialog,
		DialogTab,
		errorText,
		Input,
		Notice
	} from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import ActionEditor from './ActionEditor.svelte';
	import ButtonTrigger from './ButtonTrigger.svelte';
	import SharePanel from '../sharing/SharePanel.svelte';
	import { allowed, EDIT, FULL, RUN } from '../access';
	import SensorTrigger from './SensorTrigger.svelte';
	import TagsInput from '../TagsInput.svelte';
	import TimedTrigger from './TimedTrigger.svelte';
	import { MAX_ACTIONS, draftOf, editable, resolve, type Draft } from './drafts';
	import { MAX_RULE_TAGS, agoText, type Rule } from '../automations';
	import { ButtonForm, SensorForm, TimedForm } from './triggers.svelte';
	import { KINDS, actionText, kindOf, whenText, type Kind, type Lists } from './describe';

	let {
		rule,
		kind: kind0 = 'timed',
		lists,
		knownTags = [],
		now: hubNow,
		onclose,
		onsaved,
		onran
	}: {
		/** Missing: a new automation. */
		rule?: Rule;
		/** A new automation's kind; an edited one keeps its own. */
		kind?: Kind;
		lists: Lists;
		/** Tags of the other automations, suggested. */
		knownTags?: string[];
		/** The hub's Unix time. */
		now?: number;
		onclose: () => void;
		onsaved: (text: string) => void;
		/** Run with the header's Run button (its last run changed). */
		onran?: () => void;
	} = $props();

	const now = $derived(hubNow ?? Date.now() / 1000);

	// Starts from the rule; later changes of the props don't reset the form.
	const start = untrack(() => rule);
	const t0 = start?.trigger;
	const kind: Kind = (t0 && kindOf(t0)) ?? untrack(() => kind0);
	const kindDef = KINDS.find((k) => k.id === kind)!;

	let open = $state(true);
	let name = $state(start?.name ?? '');
	let sharing = $state<SharePanel>();
	/** Shared with the account only to view or switch on and off: nothing to save here. */
	const readOnly = !!start && !allowed(start.access, EDIT);
	let tags = $state([...(start?.tags ?? [])]);
	/** What starts it: the kind's form, its `value` none while incomplete. */
	const form =
		kind === 'timed'
			? new TimedForm(t0)
			: kind === 'value'
				? new SensorForm(t0, () => lists)
				: new ButtonForm(t0, () => lists);
	const trigger = $derived(form.value);

	let drafts = $state<Draft[]>(
		untrack(() => {
			const shown = start?.actions.filter(editable) ?? [];
			return shown.length ? shown.map((a) => draftOf(a, lists)) : [draftOf(undefined, lists)];
		})
	);
	/** Kept as they are. */
	const hidden = start?.actions.filter((a) => !editable(a)) ?? [];

	let busy = $state(false);
	let error = $state<string>();
	let ran = $state<string>();

	const held = $derived(trigger?.type === 'button' && trigger.gesture === 'hold');
	const resolved = $derived(drafts.map((d) => resolve(d, lists, held)));
	const canAdd = $derived(drafts.length + hidden.length < MAX_ACTIONS);
	const actionReady = $derived(resolved.every((r) => r.action));

	const whenSummary = $derived(trigger && whenText(trigger, lists, now));
	const thenSummary = $derived(
		actionReady ? resolved.map((r) => actionText(r.action!, lists)).join(', ') : undefined
	);

	const addAction = () => drafts.push(draftOf(undefined, lists));
	const removeAction = (id: number) => (drafts = drafts.filter((d) => d.id !== id));

	function close() {
		open = false;
		onclose();
	}

	async function run(fn: () => Promise<unknown>, done: string) {
		busy = true;
		error = undefined;
		try {
			await fn();
			onsaved(done);
			close();
		} catch (e) {
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	/** Its actions once now, as if triggered (as saved, not as edited here). */
	async function runNow(id: number) {
		busy = true;
		error = ran = undefined;
		try {
			await api(`/api/v1/controller/automations/${id}/run`, { method: 'POST' });
			ran = `${start?.name || 'Automation'} ran.`;
			onran?.();
		} catch (e) {
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	function save() {
		if (!trigger || !actionReady) return;
		const actions = [...resolved.map((r) => r.action!), ...hidden];
		// A new time for a one-off: it runs again.
		const enabled = trigger.type === 'once' ? true : undefined;
		const body = {
			name: name.trim(),
			tags,
			enabled,
			trigger,
			actions
		};
		void run(
			async () => {
				if (!start) return api('/api/v1/controller/automations', { body });
				await api(`/api/v1/controller/automations/${start.id}`, {
					method: 'PUT',
					body: { ...body, ...sharing?.changes() }
				});
			},
			start ? 'Automation saved.' : 'Automation added.'
		);
	}

	const remove = (id: number) =>
		run(
			() => api(`/api/v1/controller/automations/${id}`, { method: 'DELETE' }),
			'Automation deleted.'
		);

	const card = 'grid gap-3 rounded-xl border border-border bg-surface-2/40 p-3';
	const cardHead = 'flex min-h-7 items-center justify-between gap-2';
	const cardTitle =
		'flex items-center gap-1.5 text-xs font-semibold tracking-wide text-muted uppercase';
</script>

<Dialog
	bind:open
	wide
	title="{start ? 'Edit' : 'New'} {kindDef.title.toLowerCase()} automation"
	onsubmit={save}
	onclose={close}
	submit={readOnly ? undefined : start ? 'Save' : 'Add'}
	submitDisabled={busy || !trigger || !actionReady}
	tabs={start
		? [
				{ id: 'automation', label: 'Automation' },
				{ id: 'sharing', label: 'Sharing' }
			]
		: undefined}
>
	{#snippet actions()}
		{#if start && allowed(start.access, RUN)}
			<Button
				variant="ghost"
				size="icon"
				class="text-muted hover:text-fg"
				aria-label="Run now"
				title="Run now"
				disabled={busy}
				onclick={() => runNow(start.id)}><Play size={16} /></Button
			>
		{/if}
	{/snippet}
	<DialogTab id="automation" class="grid gap-3">
		<section class="{card} sm:grid-cols-2" aria-label="Name and tags">
			<label class="grid content-start gap-1">
				<span class={cardTitle}>Name</span>
				<Input maxlength={31} bind:value={name} placeholder="Optional, e.g. Morning" />
			</label>
			<div class="grid content-start gap-1">
				<span class={cardTitle}>Tags</span>
				<TagsInput bind:tags known={knownTags} max={MAX_RULE_TAGS} id="espm-rule-tags" />
			</div>
		</section>
		{#if readOnly}
			<Notice tone="info"
				>{start?.owner} shared this automation with you to look at, not to change.</Notice
			>
		{/if}
		<section class={card} aria-label="When">
			<header class={cardHead}>
				<span class={cardTitle}><kindDef.icon size={14} /> When</span>
			</header>
			{#if form instanceof TimedForm}
				<TimedTrigger {form} {now} />
			{:else if form instanceof SensorForm}
				<SensorTrigger {form} {lists} />
			{:else}
				<ButtonTrigger {form} {lists} />
			{/if}
		</section>
		<section class={card} aria-label="Then">
			<header class={cardHead}>
				<span class={cardTitle}>Then</span>
			</header>
			{#each drafts as d, i (d.id)}
				{#if i}<hr class="m-0 border-border" />{/if}
				<ActionEditor
					bind:draft={drafts[i]}
					resolved={resolved[i]}
					{lists}
					label="Action {i + 1}"
					onremove={drafts.length > 1 ? () => removeAction(d.id) : undefined}
				/>
			{/each}
			{#if canAdd}
				<button
					type="button"
					class="flex items-center justify-center gap-1.5 rounded-md border border-dashed border-border-strong py-1.5 text-xs font-medium text-muted hover:border-accent hover:text-accent"
					onclick={addAction}><Plus size={14} /> Add action</button
				>
			{/if}
		</section>
		{#if whenSummary && thenSummary}
			<p class="m-0 rounded-lg bg-accent-soft/60 px-3 py-2 text-sm" aria-live="polite">
				<span class="font-semibold">{whenSummary}</span>
				<span class="text-muted">→</span>
				{thenSummary}
			</p>
		{/if}
		{#if start}
			{#if start.enabled && start.problem}
				<Notice tone="warn">Not running: {start.problem}</Notice>
			{/if}
			<p class="m-0 text-xs text-muted">
				Last run: {start.lastRun ? agoText(start.lastRun, now) : 'never'}
			</p>
		{/if}
		{#if start && allowed(start.access, FULL)}
			<ConfirmDialog
				label="Delete automation…"
				disabled={busy}
				title="Delete this automation?"
				confirm="Delete"
				onconfirm={() => remove(start.id)}
			/>
		{/if}
	</DialogTab>
	{#if start}
		<DialogTab id="sharing">
			<SharePanel bind:this={sharing} item={start} kind="automation" />
		</DialogTab>
	{/if}
	{#if error}<div class="mt-3"><Notice tone="err">{error}</Notice></div>
	{:else if ran}<div class="mt-3"><Notice tone="ok">{ran}</Notice></div>{/if}
</Dialog>
