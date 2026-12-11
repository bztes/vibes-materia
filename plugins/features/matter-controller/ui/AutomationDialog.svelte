<!--
  Makes or edits an automation of one kind (its tab's): what starts it (TimeTrigger, OnceTrigger,
  ButtonTrigger, SensorTrigger), then the actions, the name and tags. Only what the account may use
  is offered. Up to `MAX_ACTIONS` actions run in order.
-->
<script lang="ts">
	import Plus from '@lucide/svelte/icons/plus';
	import { api, Button, Dialog, errorText, Input, Notice } from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import ActionEditor from './ActionEditor.svelte';
	import ButtonTrigger from './ButtonTrigger.svelte';
	import OnceTrigger from './OnceTrigger.svelte';
	import OwnerSelect from './OwnerSelect.svelte';
	import SensorTrigger from './SensorTrigger.svelte';
	import TagsInput from './TagsInput.svelte';
	import TimeTrigger from './TimeTrigger.svelte';
	import { MAX_ACTIONS, draftOf, editable, resolve, type Draft } from './drafts';
	import { MAX_RULE_TAGS, type Rule, type Trigger } from './automations';
	import { ButtonForm, OnceForm, SensorForm, TimeForm } from './triggers.svelte';
	import { KINDS, actionText, whenText, type Kind, type Lists } from './describe';

	let {
		rule,
		kind: kind0 = 'time',
		lists,
		tags: tags0 = [],
		knownTags = [],
		now: hubNow,
		onclose,
		onsaved
	}: {
		/** Missing: a new automation. */
		rule?: Rule;
		/** A new automation's kind; an edited one keeps its own. */
		kind?: Kind;
		lists: Lists;
		/** A new automation's tags to start with. */
		tags?: string[];
		/** Tags of the other automations, suggested. */
		knownTags?: string[];
		/** The hub's Unix time. */
		now?: number;
		onclose: () => void;
		onsaved: (text: string) => void;
	} = $props();

	const now = $derived(hubNow ?? Date.now() / 1000);

	// Starts from the rule; later changes of the props don't reset the form.
	const start = untrack(() => rule);
	const t0 = start?.trigger;
	const kind: Kind = t0 && t0.type !== 'unknown' ? t0.type : untrack(() => kind0);
	const kindDef = KINDS.find((k) => k.id === kind)!;

	let open = $state(true);
	let confirmDelete = $state(false);
	let name = $state(start?.name ?? '');
	let owner = $state(start?.ownerId);
	let tags = $state([...(start?.tags ?? untrack(() => tags0))]);
	/** What starts it: the kind's form, its `value` none while incomplete. */
	const form =
		kind === 'time'
			? new TimeForm(t0)
			: kind === 'once'
				? new OnceForm(t0)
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

	const held = $derived(trigger?.type === 'button' && trigger.gesture === 'hold');
	const resolved = $derived(drafts.map((d) => resolve(d, lists, held)));
	const canAdd = $derived(drafts.length + hidden.length < MAX_ACTIONS);
	const actionReady = $derived(resolved.every((r) => r.action));

	const whenSummary = $derived.by(() => {
		if (!trigger) return undefined;
		const shown = (
			trigger.type === 'once' && 'in' in trigger
				? { type: 'once', at: Math.floor(now) + trigger.in * 60 }
				: trigger
		) as Trigger;
		return whenText(shown, lists, now);
	});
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

	function save() {
		if (!trigger || !actionReady) return;
		const actions = [...resolved.map((r) => r.action!), ...hidden];
		// A new time for a one-off: it runs again.
		const enabled = kind === 'once' ? true : undefined;
		const body = {
			name: name.trim(),
			tags,
			enabled,
			trigger,
			actions,
			owner: owner !== start?.ownerId ? owner : undefined
		};
		void run(
			() =>
				start
					? api(`/api/v1/controller/automations/${start.id}`, { method: 'PUT', body })
					: api('/api/v1/controller/automations', { body }),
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
>
	<div class="grid gap-3">
		<Input
			maxlength={31}
			aria-label="Name"
			bind:value={name}
			placeholder="Name (optional), e.g. Morning"
		/>
		<div class="grid gap-1 text-sm">
			<span class="text-muted">Tags (optional) – the list can group automations by them</span>
			<TagsInput bind:tags known={knownTags} max={MAX_RULE_TAGS} id="espm-rule-tags" />
		</div>
		{#if start}<OwnerSelect bind:value={owner} />{/if}
		<section class={card} aria-label="When">
			<header class={cardHead}>
				<span class={cardTitle}><kindDef.icon size={14} /> When</span>
			</header>
			{#if form instanceof TimeForm}
				<TimeTrigger {form} />
			{:else if form instanceof OnceForm}
				<OnceTrigger {form} {now} />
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
		{#if error}<Notice tone="err">{error}</Notice>{/if}
	</div>
	{#snippet footer()}
		<Button variant="primary" type="submit" disabled={busy || !trigger || !actionReady}
			>{start ? 'Save' : 'Add automation'}</Button
		>
		<Button variant="ghost" onclick={close}>Cancel</Button>
		{#if start}
			{#if confirmDelete}
				<Button variant="danger" class="ml-auto" disabled={busy} onclick={() => remove(start.id)}
					>Delete automation</Button
				>
			{:else}
				<Button variant="ghost" class="ml-auto text-err" onclick={() => (confirmDelete = true)}
					>Delete…</Button
				>
			{/if}
		{/if}
	{/snippet}
</Dialog>
