<!-- Pick a peripheral to add. Peripherals come from plugins (also external repositories). -->
<script lang="ts">
	import { addPeripheral, type Resolved } from '#lib/core/engine.ts';
	import type { FirmwareConfig } from '#lib/core/model.ts';
	import { peripherals } from '#lib/core/registry.ts';
	import { noBoardFor } from '#lib/core/validate.ts';
	import {
		Badge,
		Code,
		Dialog,
		PluginIcon,
		IconTile,
		SectionTitle,
		OptionCard
	} from '#lib/ui/index.ts';
	import { deviceTypeNames } from '#sdk/matter';

	let {
		open = $bindable(false),
		config,
		resolved
	}: { open?: boolean; config: FirmwareConfig; resolved: Resolved } = $props();

	const CATEGORIES: Record<string, string> = {
		sensor: 'Sensors',
		actuator: 'Switches & actuators',
		climate: 'Climate',
		lighting: 'Lighting',
		input: 'Inputs',
		other: 'Other'
	};
	const groups = $derived(
		Object.entries(CATEGORIES)
			.map(([id, title]) => ({
				id,
				title,
				list: peripherals.all().filter((s) => (s.category ?? 'other') === id)
			}))
			.filter((g) => g.list.length)
	);
	const taken = (id: string) =>
		!peripherals.get(id).multiple && config.peripherals.some((s) => s.peripheral === id);
	/** No board runs it with the rest. */
	const blocked = (id: string) => noBoardFor(resolved, peripherals.get(id));

	function add(id: string) {
		addPeripheral(config, id);
		open = false;
		requestAnimationFrame(() =>
			document
				.getElementById(`peripheral:${config.peripherals.at(-1)?.uid}`)
				?.scrollIntoView({ behavior: 'smooth', block: 'center' })
		);
	}
</script>

<Dialog bind:open title="Add a peripheral" wide>
	{#each groups as g (g.id)}
		<SectionTitle class="mb-2">{g.title}</SectionTitle>
		<div class="mb-6 grid gap-3 sm:grid-cols-2">
			{#each g.list as s (s.id)}
				{const reason = $derived(taken(s.id) ? 'Already added (one per device).' : blocked(s.id))}
				<OptionCard disabled={!!reason} onclick={() => add(s.id)}>
					<IconTile><PluginIcon name={s.icon} /></IconTile>
					<span class="grid min-w-0 gap-1">
						<span class="flex flex-wrap items-center gap-1.5 text-sm font-semibold">
							{s.name}
							{#if s.multiple}<Badge>multiple</Badge>{/if}
							{#if s.dir.startsWith('plugins/external/')}<Badge tone="info">external</Badge>{/if}
						</span>
						<span class="text-xs text-muted">{reason ?? s.description}</span>
						<span class="text-[11px] text-muted/80">
							{deviceTypeNames(s.matter.endpoints)}{s.version ? ` · v${s.version}` : ''}
						</span>
					</span>
				</OptionCard>
			{/each}
		</div>
	{/each}
	<p class="text-xs text-muted">
		Peripherals are plugins in <Code>plugins/peripherals/&lt;id&gt;</Code> or
		<Code>plugins/external/&lt;repo&gt;/&lt;id&gt;</Code> – see the README to write your own.
	</p>
</Dialog>
