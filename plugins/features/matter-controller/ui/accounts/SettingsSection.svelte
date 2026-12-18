<!-- A card of a settings page: title, what it is about, its content (and actions beside the title). -->
<script lang="ts">
	import type { Snippet } from 'svelte';

	let {
		title,
		hint,
		actions,
		flush = false,
		children
	}: {
		title: string;
		hint?: string;
		actions?: Snippet;
		/** Content without padding, e.g. a list running edge to edge. */
		flush?: boolean;
		children: Snippet;
	} = $props();
</script>

<section class="overflow-hidden rounded-card border border-border bg-surface shadow-card">
	<div class="flex items-start gap-3 border-b border-border px-4 py-3 sm:px-5">
		<div class="grid min-w-0 flex-1">
			<h3 class="m-0 text-sm font-semibold">{title}</h3>
			{#if hint}<p class="m-0 mt-0.5 text-sm text-muted">{hint}</p>{/if}
		</div>
		{#if actions}<div class="shrink-0">{@render actions()}</div>{/if}
	</div>
	<div class={flush ? '' : 'p-4 sm:p-5'}>{@render children()}</div>
</section>
