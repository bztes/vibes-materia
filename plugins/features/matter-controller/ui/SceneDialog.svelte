<!--
  Making or editing a scene (set by the hub, espm_scenes.cpp): which endpoints it switches and how.
  Opened with `create()` or `edit(scene)`; new members
  start from the endpoint's current state.
-->
<script lang="ts">
	import {
		api,
		Badge,
		Button,
		Checkbox,
		Dialog,
		errorText,
		Input,
		Notice,
		Select,
		Toggle
	} from '#sdk/device-ui';
	import { kelvin, WARMTH_TRACK } from './actions';
	import Range from './clusters/Range.svelte';
	import { CLUSTER, hasCluster } from './matter';
	import OwnerSelect from './OwnerSelect.svelte';
	import {
		endpointName,
		levelToPercent,
		percentToLevel,
		splitKey,
		type Choice,
		type Member,
		type Scene
	} from './automations';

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

	let open = $state(false);
	let editing = $state<Scene>();
	let confirmDelete = $state(false);
	let name = $state('');
	let owner = $state<number>();
	let rows = $state<Row[]>([]);
	let adding = $state('');
	let busy = $state(false);
	let error = $state<string>();

	const epOf = (key: string) => targets.find((t) => t.key === key)?.ep;
	const unused = $derived(targets.filter((t) => !rows.some((r) => r.key === t.key)));

	function reset(scene?: Scene) {
		editing = scene;
		name = scene?.name ?? '';
		owner = scene?.ownerId;
		adding = '';
		confirmDelete = false;
		error = undefined;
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
	}

	/** Add an endpoint as it is now. */
	function add(key: string) {
		const ep = epOf(key);
		if (!ep) return;
		rows.push({
			key,
			on: ep.on ?? true,
			brightness: hasCluster(ep, CLUSTER.levelControl)
				? levelToPercent(ep.level ?? 254)
				: undefined,
			mireds: hasCluster(ep, CLUSTER.colorControl) ? (ep.colorTemperature ?? undefined) : undefined
		});
		adding = '';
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
		const body = {
			name: name.trim(),
			members: members(),
			owner: owner !== editing?.ownerId ? owner : undefined
		};
		void run(() =>
			id
				? api(`/api/v1/controller/scenes/${id}`, { method: 'PUT', body })
				: api('/api/v1/controller/scenes', { body })
		);
	}

	const remove = (scene: Scene) =>
		run(() => api(`/api/v1/controller/scenes/${scene.id}`, { method: 'DELETE' }));
</script>

<Dialog bind:open wide title={editing ? 'Edit scene' : 'New scene'} onsubmit={save}>
	<div class="grid gap-3">
		<label class="grid gap-1 text-sm">
			<span class="text-muted">Name</span>
			<Input maxlength={31} bind:value={name} placeholder="e.g. Movie night" required />
		</label>
		{#if editing && open}<OwnerSelect bind:value={owner} />{/if}
		{#if editing && !editing.mine}
			<p class="m-0 text-xs text-muted">Belongs to <Badge>{editing.owner}</Badge></p>
		{/if}
		{#each rows as row, i (row.key)}
			{@const ep = epOf(row.key)}
			<div class="grid gap-2 rounded-md border border-border bg-surface p-2 text-sm">
				<div class="flex items-center gap-2">
					<Toggle bind:checked={row.on} label="On" />
					<span class="min-w-0 flex-1 font-medium">
						{endpointName(targets, ...splitKey(row.key))}
						<span class="font-normal text-muted">{row.on ? 'on' : 'off'}</span>
					</span>
					<Button
						size="sm"
						variant="ghost"
						aria-label="Remove from the scene"
						onclick={() => rows.splice(i, 1)}>Remove</Button
					>
				</div>
				{#if row.on && ep && hasCluster(ep, CLUSTER.levelControl)}
					<div class="flex items-start gap-2">
						<Checkbox
							class="mt-0.5"
							aria-label="Set the brightness"
							checked={row.brightness !== undefined}
							onchange={(e) => (row.brightness = e.currentTarget.checked ? 80 : undefined)}
						/>
						{#if row.brightness !== undefined}
							<div class="flex-1">
								<Range
									label="Brightness"
									format={(v) => `${v} %`}
									min={1}
									value={row.brightness}
									onchange={(v) => (row.brightness = v)}
								/>
							</div>
						{:else}
							<span class="text-muted">Brightness as it is</span>
						{/if}
					</div>
				{/if}
				{#if row.on && ep && hasCluster(ep, CLUSTER.colorControl)}
					<div class="flex items-start gap-2">
						<Checkbox
							class="mt-0.5"
							aria-label="Set the warmth"
							checked={row.mireds !== undefined}
							onchange={(e) =>
								(row.mireds = e.currentTarget.checked ? (ep.colorTemperature ?? 370) : undefined)}
						/>
						{#if row.mireds !== undefined}
							<div class="flex-1">
								<Range
									label="Warmth"
									format={(k) => `${k} K`}
									track={WARMTH_TRACK}
									min={kelvin(ep.colorTempMax || 500)}
									max={kelvin(ep.colorTempMin || 153)}
									step={100}
									value={kelvin(row.mireds)}
									onchange={(k) => (row.mireds = Math.round(1e6 / k))}
								/>
							</div>
						{:else}
							<span class="text-muted">Warmth as it is</span>
						{/if}
					</div>
				{/if}
			</div>
		{/each}

		{#if rows.length < MAX_MEMBERS && unused.length}
			<label class="grid gap-1 text-sm">
				<span class="text-muted">Add a device (starts as it is now)</span>
				<Select placeholder="Device…" bind:value={adding} onchange={() => add(adding)}>
					{#each unused as t (t.key)}
						<option value={t.key}>{t.label}</option>
					{/each}
				</Select>
			</label>
		{/if}

		{#if !rows.length}
			<p class="m-0 text-sm text-muted">Add the devices the scene sets.</p>
		{/if}
		{#if error}<Notice tone="err">{error}</Notice>{/if}
	</div>
	{#snippet footer()}
		<Button variant="primary" type="submit" disabled={busy || !rows.length || !name.trim()}
			>{editing ? 'Save' : 'Add scene'}</Button
		>
		<Button variant="ghost" onclick={() => (open = false)}>Cancel</Button>
		{#if editing}
			{@const scene = editing}
			{#if confirmDelete}
				<Button variant="danger" class="ml-auto" disabled={busy} onclick={() => remove(scene)}
					>Delete {scene.name}</Button
				>
			{:else}
				<Button variant="ghost" class="ml-auto text-err" onclick={() => (confirmDelete = true)}
					>Delete…</Button
				>
			{/if}
		{/if}
	{/snippet}
</Dialog>
