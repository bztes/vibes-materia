<!-- Fan Control cluster (0x0202): fan mode. -->
<script lang="ts">
	import { Segmented } from '#sdk/device-ui';
	import { ACTIONS, send } from '../actions';
	import { FAN_MODES } from '../matter';
	import type { ClusterProps } from './types';

	let { node, ep, disabled = false, readonly = false, run }: ClusterProps = $props();
</script>

{#if readonly}
	<div class="flex items-baseline justify-between gap-2 text-sm">
		<span class="text-muted">Fan</span>
		<span class="font-medium"
			>{FAN_MODES.find((m) => m.value === String(ep.fanMode))?.label ?? '–'}</span
		>
	</div>
{:else}
	<div class="grid gap-1.5">
		<span class="text-sm text-muted">Fan</span>
		<Segmented
			label="Fan"
			options={FAN_MODES}
			value={ep.fanMode == null ? undefined : String(ep.fanMode)}
			{disabled}
			onchange={(m) => run(() => send(node, ep.id, ACTIONS.fanMode.op(Number(m))))}
		/>
	</div>
{/if}
