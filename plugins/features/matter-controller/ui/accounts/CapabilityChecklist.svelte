<!-- The capabilities to tick for an account or group; admin and groups' ones are ticked and fixed. -->
<script lang="ts">
	import { Badge, CAPABILITIES, CAPABILITY_INFO, Checkbox } from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';

	let {
		caps = $bindable(),
		admin,
		via = () => []
	}: {
		caps: Capability[];
		/** Has admin, which gives every other capability. */
		admin: boolean;
		/** The groups that give a capability. */
		via?: (cap: Capability) => string[];
	} = $props();

	function toggle(cap: Capability, on: boolean) {
		caps = CAPABILITIES.filter((c) => (c === cap ? on : caps.includes(c)));
	}
</script>

<ul class="m-0 grid list-none divide-y divide-border p-0">
	{#each CAPABILITIES as cap (cap)}
		{const from = $derived(via(cap))}
		{const fixed = $derived(from.length > 0 || (cap !== 'admin' && admin))}
		<li class="px-4 py-2.5 sm:px-5">
			<Checkbox
				checked={caps.includes(cap) || fixed}
				disabled={fixed}
				onchange={(e) => toggle(cap, e.currentTarget.checked)}
			>
				<span class="grid">
					<span class="flex flex-wrap items-center gap-1.5 font-medium">
						{CAPABILITY_INFO[cap].label}
						{#if from.length}<Badge tone="info" class="py-px">from {from.join(', ')}</Badge>{/if}
					</span>
					<span class="text-xs text-muted">{CAPABILITY_INFO[cap].description}</span>
				</span>
			</Checkbox>
		</li>
	{/each}
</ul>
