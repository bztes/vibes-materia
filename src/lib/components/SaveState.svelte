<!-- Whether what autosaves is saved. -->
<script lang="ts" module>
	export type Saving = 'saved' | 'dirty' | 'saving' | 'error';
</script>

<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import { Spinner } from '#lib/ui/index.ts';

	let { saving, error }: { saving: Saving; error: string } = $props();
</script>

{#if saving === 'error'}
	<span class="text-err" title={error}>Not saved – {error}</span>
{:else}
	<span class="flex items-center gap-1 text-muted">
		{#if saving === 'saved'}<Check size={14} />Saved{:else}<Spinner />Saving…{/if}
	</span>
{/if}
