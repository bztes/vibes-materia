<!-- A part of a page or dialog under a small title (none: just the content). -->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import SectionTitle from './SectionTitle.svelte';

	let {
		title,
		as = 'h3',
		children
	}: { title?: string; as?: 'h2' | 'h3' | 'h4'; children: Snippet } = $props();
</script>

<section class="grid min-w-0 gap-2">
	{#if title}<SectionTitle {as}>{title}</SectionTitle>{/if}
	{@render children()}
</section>
