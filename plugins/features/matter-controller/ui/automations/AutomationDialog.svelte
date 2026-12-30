<!--
  Makes or edits an automation of one kind (its tab's), one thing per screen. The overview lists
  what starts it and its actions as lines (NavRow), a tap opens that one's screen – what starts it
  (TimedTrigger, ButtonTrigger, SensorTrigger), an action (ActionEditor), who it is shared with –
  and Back or Done return; below them its name and tags. A new one walks through it first: what
  starts it, its first action, then the overview with Add. Up to `MAX_ACTIONS` actions run in order.
  Only what the account may use is offered; what is saved stays, and is only sent, once changed.
  Shared only to view or run, When and Then are plain lines without screens. An existing one the
  account may run has Run on the overview: its actions once now, the dialog stays open (`onran`).
  It also says when it last ran and, if the hub can't run it, why.
-->
<script lang="ts">
	import Play from '@lucide/svelte/icons/play';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import Users from '@lucide/svelte/icons/users';
	import Zap from '@lucide/svelte/icons/zap';
	import {
		api,
		Button,
		ConfirmDialog,
		Dialog,
		errorText,
		Input,
		Notice,
		SectionTitle,
		Section
	} from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import ActionEditor from './ActionEditor.svelte';
	import AddRow from './AddRow.svelte';
	import ButtonTrigger from './ButtonTrigger.svelte';
	import NavRow from './NavRow.svelte';
	import ScreenHeading from './ScreenHeading.svelte';
	import SharePanel from '../sharing/SharePanel.svelte';
	import { allowed, EDIT, FULL, RUN } from '../access';
	import SensorTrigger from './SensorTrigger.svelte';
	import TagsInput from '../TagsInput.svelte';
	import TimedTrigger from './TimedTrigger.svelte';
	import { MAX_ACTIONS, draftOf, editable, isEmpty, resolve, type Draft } from './drafts';
	import { MAX_RULE_TAGS, agoText, type Rule } from '../automations';
	import { ButtonForm, SensorForm, TimedForm } from './triggers.svelte';
	import { KINDS, actionText, kindOf, whenText, type Kind, type Lists } from './describe';
	import { list } from './styles';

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
		/** Run with the overview's Run button (its last run changed). */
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
	const picks0 = untrack(() => form.picks);
	const triggerChanged = $derived(!start || form.picks !== picks0);
	/** The saved one until changed, also if the form can't show it (a time that has passed, no access). */
	const trigger = $derived(t0 && t0.type !== 'unknown' && !triggerChanged ? t0 : form.value);

	const shown = start?.actions.filter(editable) ?? [];
	let drafts = $state<Draft[]>(
		untrack(() =>
			shown.length ? shown.map((a) => draftOf(a, lists)) : [draftOf(undefined, lists)]
		)
	);
	/** Kept as they are. */
	const hidden = start?.actions.filter((a) => !editable(a)) ?? [];

	/** The screen shown; `action`: the one of `current`. */
	type Screen = 'overview' | 'when' | 'action' | 'sharing';
	let screen = $state<Screen>(start ? 'overview' : 'when');
	/** A new one, walked through until its overview. */
	let guided = $state(!start);
	let current = $state(untrack(() => drafts[0].id));

	let busy = $state(false);
	let error = $state<string>();
	let ran = $state<string>();

	const held = $derived(trigger?.type === 'button' && trigger.gesture === 'hold');
	const resolved = $derived(drafts.map((d) => resolve(d, lists, held)));
	const canAdd = $derived(drafts.length + hidden.length < MAX_ACTIONS);
	const actionReady = $derived(resolved.every((r) => r.action));
	const actionsChanged = $derived(
		!start || JSON.stringify(resolved.map((r) => r.action)) !== JSON.stringify(shown)
	);
	const index = $derived(
		Math.max(
			0,
			drafts.findIndex((d) => d.id === current)
		)
	);

	const whenSummary = $derived(trigger && whenText(trigger, lists, now));

	/** What the screen asks, under the title bar. */
	const QUESTION: Record<Kind, string> = {
		timed: 'When should it run?',
		button: 'Which button starts it?',
		value: 'Which sensor starts it?'
	};

	const title = $derived.by(() => {
		if (screen === 'when') return 'When';
		if (screen === 'action') return drafts.length > 1 ? `Action ${index + 1}` : 'Then';
		if (screen === 'sharing') return 'Sharing';
		if (!start) return `New ${kindDef.title.toLowerCase()} automation`;
		return start.name || 'Automation';
	});
	const submitLabel = $derived.by(() => {
		if (screen !== 'overview') return guided ? 'Next' : 'Done';
		if (readOnly) return undefined;
		return start ? 'Save' : 'Add';
	});
	const submitDisabled = $derived.by(() => {
		if (busy) return true;
		if (screen === 'overview') return !trigger || !actionReady;
		if (screen === 'when') return !trigger;
		if (screen === 'action') return !resolved[index]?.action;
		return false;
	});
	/** Back to where the screen came from; none on the first one (Cancel instead). */
	const back = $derived.by(() => {
		if (screen === 'overview' || (guided && screen === 'when')) return undefined;
		return () => {
			if (guided) return show('when');
			// An added action left without picking anything is dropped.
			if (screen === 'action' && drafts.length > 1 && isEmpty(drafts[index]))
				return removeAction(drafts[index].id);
			show('overview');
		};
	});

	function show(to: Screen, id?: number) {
		error = ran = undefined;
		if (id !== undefined) current = id;
		screen = to;
	}

	function addAction() {
		const d = draftOf(undefined, lists);
		drafts.push(d);
		show('action', d.id);
	}

	function removeAction(id: number) {
		drafts = drafts.filter((d) => d.id !== id);
		show('overview');
	}

	function close() {
		open = false;
		onclose();
	}

	function submit() {
		if (screen === 'overview') return save();
		if (guided && screen === 'when') return show('action', drafts[0].id);
		guided = false;
		show('overview');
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
		// Only what changed: the hub checks the access to what it is sent, and refuses a time that has passed.
		const body = {
			name: name.trim(),
			tags,
			// A new time for a one-off: it runs again.
			enabled: triggerChanged && trigger.type === 'once' ? true : undefined,
			trigger: triggerChanged ? trigger : undefined,
			actions: actionsChanged ? [...resolved.map((r) => r.action!), ...hidden] : undefined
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
</script>

<Dialog
	bind:open
	{title}
	onsubmit={submit}
	onclose={close}
	onback={back}
	submit={submitLabel}
	{submitDisabled}
>
	<div class="flex flex-1 flex-col gap-5">
		<!-- What starts it -->
		<div class={['grid gap-5', screen !== 'when' && 'hidden']}>
			<ScreenHeading text={QUESTION[kind]} hint={guided ? 'Step 1 of 2' : undefined} />
			{#if form instanceof TimedForm}
				<TimedTrigger {form} {now} />
			{:else if form instanceof SensorForm}
				<SensorTrigger {form} {lists} />
			{:else}
				<div class="grid gap-3"><ButtonTrigger {form} {lists} /></div>
			{/if}
		</div>

		<!-- An action: all stay rendered, so each keeps its place in the list. -->
		{#each drafts as d, i (d.id)}
			<div
				class={[
					'flex flex-1 flex-col gap-5',
					(screen !== 'action' || current !== d.id) && 'hidden'
				]}
			>
				<ScreenHeading text="What should happen?" hint={guided ? 'Step 2 of 2' : undefined} />
				<ActionEditor bind:draft={drafts[i]} resolved={resolved[i]} {lists} />
				{#if drafts.length > 1}
					<Button
						variant="ghost"
						class="mt-auto self-center text-err hover:text-err"
						onclick={() => removeAction(d.id)}
					>
						<Trash2 size={16} /> Remove this action
					</Button>
				{/if}
			</div>
		{/each}

		{#if start}
			<div class={['grid gap-4', screen !== 'sharing' && 'hidden']}>
				<SharePanel bind:this={sharing} item={start} kind="automation" />
			</div>
		{/if}

		{#if screen === 'overview'}
			{#if start?.enabled && start.problem}
				<Notice tone="warn">Not running: {start.problem}</Notice>
			{/if}
			{#if readOnly}
				<Notice tone="info">
					{start?.owner} shared this automation with you to look at, not to change.
				</Notice>
			{/if}

			<Section title="When">
				<div class={list}>
					<NavRow
						icon={kindDef.icon}
						value={whenSummary}
						placeholder="Not set yet"
						warn
						onclick={readOnly ? undefined : () => show('when')}
					/>
				</div>
			</Section>

			<Section title="Then">
				<div class={list}>
					{#each drafts as d, i (d.id)}
						{const action = $derived(resolved[i].action)}
						<NavRow
							icon={Zap}
							value={action && actionText(action, lists)}
							placeholder="Pick a device or scene"
							warn
							onclick={readOnly ? undefined : () => show('action', d.id)}
						/>
					{/each}
					{#if canAdd && !readOnly}
						<AddRow onclick={addAction}>Add action</AddRow>
					{/if}
				</div>
			</Section>

			<section class="grid gap-3 sm:grid-cols-2">
				<label class="grid content-start gap-1.5">
					<SectionTitle as="span">Name</SectionTitle>
					<Input
						maxlength={31}
						bind:value={name}
						placeholder={whenSummary ?? 'e.g. Morning'}
						disabled={readOnly}
					/>
				</label>
				<div class="grid content-start gap-1.5">
					<SectionTitle as="span">Tags</SectionTitle>
					<TagsInput
						bind:tags
						known={knownTags}
						max={MAX_RULE_TAGS}
						disabled={readOnly}
						id="espm-rule-tags"
					/>
				</div>
			</section>

			{#if start}
				<div class={list}>
					<NavRow
						icon={Users}
						label="Sharing"
						value={sharing?.line()}
						onclick={() => show('sharing')}
					/>
					<NavRow label="Last run" value={start.lastRun ? agoText(start.lastRun, now) : 'Never'}>
						{#snippet trailing()}
							{#if allowed(start.access, RUN)}
								<Button variant="secondary" disabled={busy} onclick={() => runNow(start.id)}>
									<Play size={16} /> Run now
								</Button>
							{/if}
						{/snippet}
					</NavRow>
				</div>
			{/if}

			{#if start && allowed(start.access, FULL)}
				<div class="mt-auto">
					<ConfirmDialog
						label="Delete automation…"
						disabled={busy}
						title="Delete this automation?"
						confirm="Delete"
						onconfirm={() => remove(start.id)}
					/>
				</div>
			{/if}
		{/if}

		{#if error}<Notice tone="err">{error}</Notice>
		{:else if ran}<Notice tone="ok">{ran}</Notice>{/if}
	</div>
</Dialog>
