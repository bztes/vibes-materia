<!-- What the inverter makes, and its power limit. -->
<script lang="ts">
	import {
		Badge,
		Button,
		Checkbox,
		Input,
		Notice,
		Poll,
		Stat,
		api,
		errorText
	} from '#sdk/device-ui';

	interface Inverter {
		online: boolean;
		power?: number;
		today?: number;
		energy?: number;
		temperature?: number;
		/** W, missing while unknown. */
		rated?: number;
		/** W, missing while unknown. */
		limit?: number;
		limitState: 'ok' | 'pending' | 'failed';
		problem?: string;
	}

	let { uid }: { uid: string } = $props();

	const path = $derived(`/api/v1/peripherals/${uid}`);
	const inverter = new Poll<Inverter>(() => path, 2000);
	const data = $derived(inverter.current);
	const pending = $derived(data?.limitState === 'pending');

	/** The limit typed in; null: the field was emptied. */
	let typed = $state<number | null>();
	let permanent = $state(true);
	let sending = $state(false);
	let error = $state<string>();
	const limit = $derived(typed === undefined ? data?.limit : typed);

	const max = $derived(data?.rated ?? 2500);
	const valid = $derived(limit != null && limit >= 0 && limit <= max);

	async function save() {
		sending = true;
		error = undefined;
		try {
			await api(path, { body: { limit, permanent } });
			await inverter.refresh();
		} catch (e) {
			error = errorText(e);
		} finally {
			sending = false;
		}
	}
</script>

{#if data}
	<div class="grid gap-4">
		{#if data.problem}<Notice tone="warn">{data.problem}</Notice>{/if}
		<div class="grid grid-cols-2 gap-3">
			<Stat label="Power" value={data.power} unit="W" />
			<Stat label="Today" value={data.today} unit="kWh" />
			<Stat label="Total" value={data.energy} unit="kWh" />
			<Stat label="Temperature" value={data.temperature} unit="°C" />
		</div>

		<div class="grid gap-3 border-t border-border pt-4">
			<div class="flex items-center justify-between text-sm">
				<span>
					Power limit now: {data.limit === undefined ? '–' : `${data.limit} W`}
					<span class="text-muted">{data.rated ? `of ${data.rated} W` : ''}</span>
				</span>
				{#if !data.online}
					<Badge>Asleep</Badge>
				{:else if pending}
					<Badge tone="warn">Sending…</Badge>
				{:else if data.limitState === 'failed'}
					<Badge tone="err">Not confirmed</Badge>
				{/if}
			</div>
			<label class="grid gap-1.5 text-sm">
				<span class="text-muted">New limit (W)</span>
				<Input
					type="number"
					min={0}
					{max}
					step={1}
					disabled={!data.online || sending}
					bind:value={() => limit, (v) => (typed = v)}
				/>
			</label>
			<Checkbox label="Keep after the night" disabled={!data.online} bind:checked={permanent} />
			{#if error}<Notice tone="err">{error}</Notice>{/if}
			<Button
				variant="primary"
				disabled={!data.online || sending || pending || !valid}
				onclick={save}
			>
				Set limit
			</Button>
		</div>
	</div>
{:else if inverter.error}
	<p class="text-sm text-err">{inverter.error}</p>
{:else}
	<p class="text-sm text-muted">Loading…</p>
{/if}
