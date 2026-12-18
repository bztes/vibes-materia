<!-- A line at the end of a `list` that adds something. -->
<script lang="ts">
	import Plus from '@lucide/svelte/icons/plus';
	import type { Snippet } from 'svelte';

	let { onclick, children }: { onclick: () => void; children: Snippet } = $props();
</script>

<button
	type="button"
	class="flex min-h-12 w-full cursor-pointer items-center gap-3 px-3 text-left text-sm font-medium text-accent transition-colors hover:bg-accent-soft/40"
	{onclick}
	><span class="grid size-8 place-items-center"><Plus size={18} /></span
	>{@render children()}</button
>
