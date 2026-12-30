<!-- A card to tap: one of a few options (`selected`: the picked one). `optionCard` for a label around a radio. -->
<script lang="ts" module>
	import { tv } from 'tailwind-variants';

	export const optionCard = tv({
		base: 'flex cursor-pointer items-start gap-3 rounded-xl border p-3.5 text-left transition-colors disabled:pointer-events-none disabled:opacity-50',
		variants: {
			selected: {
				true: 'border-accent bg-accent-soft/50 ring-2 ring-accent/20',
				false: 'border-border bg-surface hover:border-accent/50 hover:bg-accent-soft/40'
			}
		},
		defaultVariants: { selected: false }
	});
</script>

<script lang="ts">
	import type { Snippet } from 'svelte';
	import type { HTMLButtonAttributes } from 'svelte/elements';

	let {
		selected = false,
		class: className,
		children,
		...rest
	}: HTMLButtonAttributes & { selected?: boolean; children: Snippet } = $props();
</script>

<button type="button" class={optionCard({ selected, class: className as string })} {...rest}>
	{@render children()}
</button>
