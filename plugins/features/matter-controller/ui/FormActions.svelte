<!-- Cancel and Save of a settings page; stays in reach while scrolling. -->
<script lang="ts">
	import { Button } from '#sdk/device-ui';

	let { busy, save, onback }: { busy: boolean; save: string; onback: () => void } = $props();
</script>

<div
	class="sticky bottom-3 z-10 flex gap-2 rounded-card border border-border bg-surface/95 p-2 shadow-popover backdrop-blur sm:justify-end"
>
	<Button variant="ghost" class="max-sm:h-11 max-sm:flex-1" onclick={onback}>Cancel</Button>
	<Button variant="primary" type="submit" disabled={busy} class="max-sm:h-11 max-sm:flex-1"
		>{busy ? 'Saving…' : save}</Button
	>
</div>
