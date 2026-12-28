<!--
  The device's own settings (per-device plugin settings, hostname, updates), edited on the device:
  GET/POST /api/v1/config. Saving restarts the device. Fields come from `device-settings.ts`. A plain
  widget: one card per group, under the section headings of the studio's device settings.
-->
<script lang="ts">
	import { Button, Checkbox, Input, Notice, Select, Spinner, api, errorText } from '#sdk/device-ui';

	type Value = string | number | boolean;
	interface Field {
		key: string;
		label: string;
		help?: string;
		type: 'text' | 'number' | 'boolean' | 'select';
		cfg: 'str' | 'int' | 'num' | 'bool';
		default: Value;
		advanced?: boolean;
		secret?: boolean;
		maxLength?: number;
		placeholder?: string;
		pattern?: { source: string; flags: string; message: string };
		min?: number;
		max?: number;
		step?: number;
		unit?: string;
		integer?: boolean;
		options?: { value: string; label: string }[];
	}
	interface Group {
		ns: string;
		name: string;
		description?: string;
		section: string;
		fields: Field[];
	}
	interface Stored {
		ns: string;
		key: string;
		value: Value;
		set?: boolean;
	}

	let { groups = [] }: { groups?: Group[] } = $props();

	const id = (ns: string, key: string) => `${ns}/${key}`;

	/** The groups by section, in the order of their first group. */
	const sections = $derived(
		[...new Set(groups.map((g) => g.section))].map((name) => ({
			name,
			groups: groups.filter((g) => g.section === name)
		}))
	);

	/** Every field with its id and compiled pattern. */
	const fields = $derived(
		groups.flatMap((g) =>
			g.fields.map((f) => ({
				ns: g.ns,
				f,
				k: id(g.ns, f.key),
				re: f.pattern && new RegExp(f.pattern.source, f.pattern.flags)
			}))
		)
	);

	/** What the device has (missing: the field's default); secrets as typed (empty = unchanged). */
	let initial = $state<Record<string, Value>>();
	let draft = $state<Record<string, Value>>({});
	/** Secrets the device has a value for. */
	let secretSet = $state<Record<string, boolean>>({});
	let loadError = $state('');
	let saving = $state(false);
	let message = $state<{ tone: 'ok' | 'err'; text: string }>();

	/** Values as the firmware returns them (text, or numbers for bools), typed as the field is. */
	function typed(f: Field, v: Value): Value {
		if (f.type === 'boolean') return v === true || v === 1 || v === '1' || v === 'true';
		if (f.type === 'number') return Number(v);
		return String(v);
	}

	async function load() {
		try {
			const { values } = await api<{ values: Stored[] }>('/api/v1/config');
			const byId = new Map(values.map((v) => [id(v.ns, v.key), v]));
			const next: Record<string, Value> = {};
			const set: Record<string, boolean> = {};
			for (const { f, k } of fields) {
				const s = byId.get(k);
				if (f.secret) set[k] = !!s?.set;
				next[k] = f.secret ? '' : typed(f, s ? s.value : f.default);
			}
			secretSet = set;
			initial = next;
			draft = { ...next };
		} catch (e) {
			loadError = errorText(e);
		}
	}
	load();

	function problem(f: Field, re: RegExp | undefined, v: Value): string | undefined {
		if (f.type === 'number') {
			const n = Number(v);
			if (v === '' || !Number.isFinite(n)) return 'A number, please.';
			if (f.integer && !Number.isInteger(n)) return 'A whole number, please.';
			if (f.min != null && n < f.min) return `At least ${f.min}.`;
			if (f.max != null && n > f.max) return `At most ${f.max}.`;
		}
		if (f.type === 'text') {
			const s = String(v);
			if (f.maxLength != null && s.length > f.maxLength)
				return `At most ${f.maxLength} characters.`;
			if (f.pattern && re && s && !re.test(s)) return f.pattern.message;
		}
	}

	/** The fields whose value differs from the device's (a secret: when something was typed). */
	const changes = $derived(
		initial
			? fields
					.filter(({ k }) => draft[k] !== initial![k])
					.map(({ ns, f, k }) => ({ ns, field: f, value: draft[k] }))
			: []
	);
	const errors = $derived(
		Object.fromEntries(fields.map(({ f, k, re }) => [k, problem(f, re, draft[k])]))
	);
	const invalid = $derived(Object.values(errors).some(Boolean));

	async function save() {
		saving = true;
		message = undefined;
		try {
			const values = changes.map(({ ns, field, value }) => ({
				ns,
				key: field.key,
				type: field.cfg,
				value:
					field.cfg === 'int'
						? Math.round(Number(value))
						: field.cfg === 'num'
							? Number(value)
							: value
			}));
			await api('/api/v1/config', { body: { values } });
			message = { tone: 'ok', text: 'Saved – the device restarts and is back in a moment.' };
			setTimeout(() => {
				saving = false;
				initial = undefined;
				load();
			}, 8000);
		} catch (e) {
			saving = false;
			message = { tone: 'err', text: errorText(e) };
		}
	}

	function reset() {
		message = undefined;
		if (initial) draft = { ...initial };
	}
</script>

{#snippet field(ns: string, f: Field)}
	{const k = $derived(id(ns, f.key))}
	{const err = $derived(errors[k])}
	{#if f.type === 'boolean'}
		<div class="grid gap-1">
			<Checkbox
				label={f.label}
				checked={draft[k] === true}
				onchange={(e) => (draft[k] = e.currentTarget.checked)}
			/>
			{#if f.help}<p class="text-xs text-muted">{f.help}</p>{/if}
		</div>
	{:else}
		<label class="grid gap-1">
			<span class="text-sm font-medium">
				{f.label}{#if f.unit}<span class="font-normal text-muted"> ({f.unit})</span>{/if}
			</span>
			{#if f.type === 'select'}
				<Select
					bind:value={() => String(draft[k]), (v) => (draft[k] = v)}
					groups={[{ label: '', options: f.options ?? [] }]}
				/>
			{:else if f.type === 'number'}
				<Input
					type="number"
					inputmode="decimal"
					min={f.min}
					max={f.max}
					step={f.step ?? (f.integer ? 1 : 'any')}
					invalid={!!err}
					bind:value={() => draft[k], (v) => (draft[k] = v ?? '')}
				/>
			{:else}
				<Input
					type={f.secret ? 'password' : 'text'}
					autocomplete={f.secret ? 'new-password' : 'off'}
					maxlength={f.maxLength}
					placeholder={f.secret
						? secretSet[k]
							? '•••••••• (unchanged)'
							: 'not set'
						: f.placeholder}
					invalid={!!err}
					bind:value={() => String(draft[k]), (v) => (draft[k] = v)}
				/>
			{/if}
			{#if err}
				<p class="text-xs text-err">{err}</p>
			{:else if f.help}
				<p class="text-xs text-muted">{f.help}</p>
			{/if}
		</label>
	{/if}
{/snippet}

{#if loadError}
	<Notice tone="err">Couldn't load the settings: {loadError}</Notice>
{:else if !initial}
	<div class="flex justify-center py-4"><Spinner /></div>
{:else}
	<form class="grid gap-6" onsubmit={(e) => (e.preventDefault(), save())}>
		{#each sections as sec (sec.name)}
			<section class="grid gap-3">
				<h2 class="m-0 text-sm font-semibold text-muted">{sec.name}</h2>
				<div class="grid gap-4 sm:grid-cols-2">
					{#each sec.groups as g (g.name)}
						{const basic = $derived(g.fields.filter((f) => !f.advanced))}
						{const advanced = $derived(g.fields.filter((f) => f.advanced))}
						{const head = $derived(`settings-${g.ns}-${g.name}`)}
						<div
							role="group"
							aria-labelledby={head}
							class="grid min-w-0 content-start gap-3 rounded-card border border-border bg-surface p-4 shadow-card"
						>
							<div>
								<h3
									id={head}
									class="m-0 truncate text-xs font-semibold tracking-wide text-muted uppercase"
								>
									{g.name}
								</h3>
								{#if g.description}<p class="m-0 mt-1 text-xs text-muted">{g.description}</p>{/if}
							</div>
							{#each basic as f (f.key)}{@render field(g.ns, f)}{/each}
							{#if advanced.length}
								<details class="grid gap-3">
									<summary class="cursor-pointer text-sm text-muted">Advanced</summary>
									<div class="mt-3 grid gap-3">
										{#each advanced as f (f.key)}{@render field(g.ns, f)}{/each}
									</div>
								</details>
							{/if}
						</div>
					{/each}
				</div>
			</section>
		{/each}

		{#if message}<Notice tone={message.tone}>{message.text}</Notice>{/if}

		<div class="flex flex-wrap items-center gap-2">
			<Button variant="primary" type="submit" disabled={saving || invalid || !changes.length}>
				{saving ? 'Saving…' : 'Save and restart'}
			</Button>
			{#if changes.length && !saving}
				<Button type="button" onclick={reset}>Discard</Button>
				<span class="text-xs text-muted">
					{changes.length} change{changes.length === 1 ? '' : 's'}
				</span>
			{/if}
		</div>
	</form>
{/if}
