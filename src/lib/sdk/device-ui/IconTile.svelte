<!-- An icon (the content) on a coloured tile, `round` in a circle. -->
<script lang="ts" module>
	import { tv, type VariantProps } from 'tailwind-variants';

	export const iconTile = tv({
		base: 'grid shrink-0 place-items-center',
		variants: {
			tone: {
				accent: 'bg-accent-soft text-accent',
				solid: 'bg-accent text-accent-fg',
				neutral: 'bg-surface-2 text-muted',
				ok: 'bg-ok-soft text-ok',
				err: 'bg-err-soft text-err',
				info: 'bg-info-soft text-info'
			},
			size: {
				xs: 'size-7 rounded-lg',
				sm: 'size-8 rounded-lg',
				md: 'size-9 rounded-lg',
				lg: 'size-10 rounded-xl',
				xl: 'size-11 rounded-xl',
				'2xl': 'size-12 rounded-xl'
			},
			round: { true: 'rounded-full' }
		},
		defaultVariants: { tone: 'accent', size: 'md' }
	});
	export type IconTileVariants = VariantProps<typeof iconTile>;
</script>

<script lang="ts">
	import type { Snippet } from 'svelte';

	let {
		tone,
		size,
		round,
		class: className,
		children
	}: IconTileVariants & { class?: string; children: Snippet } = $props();
</script>

<span class={iconTile({ tone, size, round, class: className })}>{@render children()}</span>
