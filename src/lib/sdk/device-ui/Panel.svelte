<!-- The surface things sit on: a bordered, rounded box. `divided`: its children are rows with lines between them. -->
<script lang="ts" module>
	import { tv } from 'tailwind-variants';

	export const panel = tv({
		base: 'rounded-card border border-border bg-surface shadow-card',
		variants: { divided: { true: 'divide-y divide-border overflow-hidden' } }
	});
</script>

<script lang="ts">
	import type { Snippet } from 'svelte';
	import type { HTMLAttributes } from 'svelte/elements';

	let {
		as = 'section',
		divided = false,
		class: className,
		children,
		...rest
	}: HTMLAttributes<HTMLElement> & {
		as?: 'section' | 'div' | 'ul';
		divided?: boolean;
		class?: string;
		children: Snippet;
	} = $props();
</script>

<svelte:element this={as} class={panel({ divided, class: className })} {...rest}>
	{@render children()}
</svelte:element>
