<!--
  Making or editing a scene (set by the hub, espm_scenes.cpp): which endpoints it switches and how,
  one thing per screen. The overview has its name and a line per device (NavRow) – a tap opens that
  device's screen: on or off, and whether to set its brightness and warmth. Devices are added and
  removed on a checklist screen; a new scene starts there, then its overview with Add.
  Opened with `create()` or `edit(scene)`; new members start from the endpoint's current state.
-->
<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import Lightbulb from '@lucide/svelte/icons/lightbulb';
	import LightbulbOff from '@lucide/svelte/icons/lightbulb-off';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import Users from '@lucide/svelte/icons/users';
	import {
		api,
		Button,
		ConfirmDialog,
		Dialog,
		errorText,
		Input,
		Notice,
		Segmented,
		Toggle,
		ItemText,
		SectionTitle,
		Section
	} from '#sdk/device-ui';
	import type { Snippet } from 'svelte';
	import { kelvin, WARMTH_TRACK } from '../actions';
	import Range from '../clusters/Range.svelte';
	import { CLUSTER, hasCluster } from '../matter';
	import AddRow from './AddRow.svelte';
	import NavRow from './NavRow.svelte';
	import ScreenHeading from './ScreenHeading.svelte';
	import SharePanel from '../sharing/SharePanel.svelte';
	import { allowed, FULL } from '../access';
	import {
		deviceGroups,
		endpointName,
		levelToPercent,
		percentToLevel,
		splitKey,
		type Member,
		type Scene
	} from '../automations';
	import type { Choice } from '../parts';
	import { list, optionRow } from './styles';

	let {
		targets,
		onchanged
	}: {
		/** Endpoints the account may switch (`switchables`). */
		targets: Choice[];
		/** After a save or delete. */
		onchanged: () => void;
	} = $props();

	/** As many as the hub keeps per scene. */
	const MAX_MEMBERS = 12;

	/** A member in the form: brightness in %, color in mireds; `undefined`: left as it is. */
	interface Row {
		key: string;
		on: boolean;
		brightness?: number;
		mireds?: number;
	}

	/** The screen shown; `device`: the one of `current`. */
	type Screen = 'overview' | 'devices' | 'device' | 'sharing';

	let open = $state(false);
	let editing = $state<Scene>();
	let name = $state('');
	let sharing = $state<SharePanel>();
	let rows = $state<Row[]>([]);
	/** The members as the form opened with them, to tell whether they were changed. */
	let members0 = '';
	let screen = $state<Screen>('overview');
	/** A new one, walked through until its overview. */
	let guided = $state(false);
	let current = $state('');
	let busy = $state(false);
	let error = $state<string>();

	const epOf = (key: string) => targets.find((t) => t.key === key)?.ep;
	const groups = $derived(deviceGroups(targets));
	const row = $derived(rows.find((r) => r.key === current));
	const picked = $derived(new Set(rows.map((r) => r.key)));
	const full = $derived(rows.length >= MAX_MEMBERS);

	function reset(scene?: Scene) {
		editing = scene;
		name = scene?.name ?? '';
		error = undefined;
		guided = !scene;
		screen = scene ? 'overview' : 'devices';
		open = true;
	}

	export function create() {
		reset();
		rows = [];
	}

	export function edit(scene: Scene) {
		reset(scene);
		rows = scene.members.map((m) => ({
			key: `${m.node}:${m.endpoint}`,
			on: m.on,
			brightness: m.level ? levelToPercent(m.level) : undefined,
			mireds: m.colorTemperature
		}));
		members0 = JSON.stringify(members());
	}

	/** Add an endpoint as it is now, or take it out again. */
	function toggle(key: string) {
		const i = rows.findIndex((r) => r.key === key);
		if (i >= 0) return void rows.splice(i, 1);
		const ep = epOf(key);
		if (!ep || full) return;
		rows.push({
			key,
			on: ep.on ?? true,
			brightness: hasCluster(ep, CLUSTER.levelControl)
				? levelToPercent(ep.level ?? 254)
				: undefined,
			mireds: hasCluster(ep, CLUSTER.colorControl) ? (ep.colorTemperature ?? undefined) : undefined
		});
	}

	function show(to: Screen, key?: string) {
		error = undefined;
		if (key !== undefined) current = key;
		screen = to;
	}

	function removeRow(key: string) {
		rows = rows.filter((r) => r.key !== key);
		show('overview');
	}

	/** What a member does, in short. */
	function summary(r: Row) {
		if (!r.on) return 'Off';
		return [
			'On',
			r.brightness !== undefined && `${r.brightness} %`,
			r.mireds !== undefined && `${kelvin(r.mireds)} K`
		]
			.filter(Boolean)
			.join(' · ');
	}

	function members(): Member[] {
		return rows.map((r) => {
			const [node, endpoint] = splitKey(r.key);
			const m: Member = { node, endpoint, on: r.on };
			if (r.on && r.brightness !== undefined) m.level = percentToLevel(r.brightness);
			if (r.on && r.mireds !== undefined) m.colorTemperature = r.mireds;
			return m;
		});
	}

	async function run(fn: () => Promise<unknown>) {
		busy = true;
		error = undefined;
		try {
			await fn();
			open = false;
			onchanged();
		} catch (e) {
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	function save() {
		const id = editing?.id;
		const body = { name: name.trim(), members: members() };
		// Members only if changed: the hub checks the access to all it is sent.
		const changed = JSON.stringify(body.members) !== members0;
		void run(async () => {
			if (!id) return api('/api/v1/controller/scenes', { body });
			await api(`/api/v1/controller/scenes/${id}`, {
				method: 'PUT',
				body: { ...body, members: changed ? body.members : undefined, ...sharing?.changes() }
			});
		});
	}

	function submit() {
		if (screen === 'overview') return save();
		guided = false;
		show('overview');
	}

	const remove = (scene: Scene) =>
		run(() => api(`/api/v1/controller/scenes/${scene.id}`, { method: 'DELETE' }));

	const title = $derived.by(() => {
		if (screen === 'devices') return 'Devices';
		if (screen === 'device') return endpointName(targets, ...splitKey(current));
		if (screen === 'sharing') return 'Sharing';
		return editing ? editing.name || 'Scene' : 'New scene';
	});
	const submitLabel = $derived(
		screen !== 'overview' ? (guided ? 'Next' : 'Done') : editing ? 'Save' : 'Add'
	);
	const submitDisabled = $derived(
		busy || (screen === 'overview' ? !rows.length || !name.trim() : guided && !rows.length)
	);
	/** Back to the overview; none there or on a new one's first screen (Cancel instead). */
	const back = $derived(screen === 'overview' || guided ? undefined : () => show('overview'));
</script>

<!-- Whether a device's setting is set by the scene, and to what (`range`). -->
{#snippet optional(label: string, set: boolean, ontoggle: (on: boolean) => void, range: Snippet)}
	<div class={list}>
		<div class="flex min-h-12 items-center gap-3 px-3">
			<span class="flex-1 text-sm font-medium">{label}</span>
			<Toggle {label} checked={set} onchange={ontoggle} />
		</div>
		<div class="px-3 py-3">
			{#if set}
				{@render range()}
			{:else}
				<p class="text-sm text-muted">Stays as it is.</p>
			{/if}
		</div>
	</div>
{/snippet}

<Dialog bind:open {title} onsubmit={submit} onback={back} submit={submitLabel} {submitDisabled}>
	<div class="flex flex-1 flex-col gap-5">
		{#if screen === 'devices'}
			<ScreenHeading
				text="Which devices does it set?"
				hint="Each starts as it is now – adjust it afterwards."
			/>
			{#each groups as g, i (i)}
				<Section as="h4" title={g.label}>
					<div class={list}>
						{#each g.options as o (o.value)}
							{const on = $derived(picked.has(o.value))}
							<button
								type="button"
								role="checkbox"
								aria-checked={on}
								disabled={!on && full}
								class={optionRow(on)}
								onclick={() => toggle(o.value)}
							>
								<span
									class={[
										'grid size-5 shrink-0 place-items-center rounded-md border',
										on ? 'border-accent bg-accent text-accent-fg' : 'border-border-strong'
									]}
								>
									{#if on}<Check size={14} strokeWidth={3} />{/if}
								</span>
								<ItemText name={o.label} detail={o.description} />
							</button>
						{/each}
					</div>
				</Section>
			{/each}
		{:else if screen === 'device' && row}
			{const ep = $derived(epOf(row.key))}
			<Segmented
				label="On or off"
				bind:value={() => (row.on ? 'on' : 'off'), (v) => (row.on = v === 'on')}
				options={[
					{ value: 'on', label: 'On' },
					{ value: 'off', label: 'Off' }
				]}
			/>
			{#if row.on && ep && hasCluster(ep, CLUSTER.levelControl)}
				{#snippet brightness()}
					<Range
						label="Brightness"
						format={(v) => `${v} %`}
						min={1}
						value={row.brightness!}
						onchange={(v) => (row.brightness = v)}
					/>
				{/snippet}
				{@render optional(
					'Set the brightness',
					row.brightness !== undefined,
					(c) => (row.brightness = c ? levelToPercent(ep.level ?? 204) : undefined),
					brightness
				)}
			{/if}
			{#if row.on && ep && hasCluster(ep, CLUSTER.colorControl)}
				{#snippet warmth()}
					<Range
						label="Warmth"
						format={(k) => `${k} K`}
						track={WARMTH_TRACK}
						min={kelvin(ep.colorTempMax || 500)}
						max={kelvin(ep.colorTempMin || 153)}
						step={100}
						value={kelvin(row.mireds!)}
						onchange={(k) => (row.mireds = Math.round(1e6 / k))}
					/>
				{/snippet}
				{@render optional(
					'Set the warmth',
					row.mireds !== undefined,
					(c) => (row.mireds = c ? (ep.colorTemperature ?? 370) : undefined),
					warmth
				)}
			{/if}
			<Button
				variant="ghost"
				class="mt-auto self-center text-err hover:text-err"
				onclick={() => removeRow(row.key)}
			>
				<Trash2 size={16} /> Remove from the scene
			</Button>
		{/if}

		{#if editing}
			<div class={['grid gap-4', screen !== 'sharing' && 'hidden']}>
				<SharePanel bind:this={sharing} item={editing} kind="scene" />
			</div>
		{/if}

		{#if screen === 'overview'}
			<label class="grid gap-1.5">
				<SectionTitle as="span">Name</SectionTitle>
				<Input maxlength={31} bind:value={name} placeholder="e.g. Movie night" required />
			</label>

			<Section title="Devices">
				<div class={list}>
					{#each rows as r (r.key)}
						<NavRow
							icon={r.on ? Lightbulb : LightbulbOff}
							label={endpointName(targets, ...splitKey(r.key))}
							value={summary(r)}
							onclick={() => show('device', r.key)}
						/>
					{/each}
					<AddRow onclick={() => show('devices')}>
						{rows.length ? 'Add or remove devices' : 'Add devices'}
					</AddRow>
				</div>
			</Section>

			{#if editing}
				<div class={list}>
					<NavRow
						icon={Users}
						label="Sharing"
						value={sharing?.line()}
						onclick={() => show('sharing')}
					/>
				</div>
			{/if}

			{#if editing && allowed(editing.access, FULL)}
				{const scene = $derived(editing)}
				<div class="mt-auto">
					<ConfirmDialog
						label="Delete scene…"
						disabled={busy}
						title="Delete {scene.name}?"
						confirm="Delete"
						onconfirm={() => remove(scene)}
					/>
				</div>
			{/if}
		{/if}
		{#if error}<Notice tone="err">{error}</Notice>{/if}
	</div>
</Dialog>
