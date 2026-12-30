<!-- The small uppercase title over a part of a page or dialog; `as="span"` for a field's label. -->
<script lang="ts" module>
	import { tv } from 'tailwind-variants';

	export const sectionTitle = tv({
		base: 'text-xs font-semibold tracking-wide text-muted uppercase'
	});
</script>

<script lang="ts">
	import type { Snippet } from 'svelte';

	let {
		as = 'h3',
		id,
		class: className,
		children
	}: {
		as?: 'h2' | 'h3' | 'h4' | 'span';
		id?: string;
		class?: string;
		children: Snippet;
	} = $props();
</script>

<svelte:element this={as} {id} class={sectionTitle({ class: className })}>
	{@render children()}
</svelte:element>
