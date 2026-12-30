<!-- A card of a page: title, what it is about, its content (and actions beside the title). -->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import { tv } from 'tailwind-variants';
	import { panel } from './Panel.svelte';

	let {
		title,
		description,
		actions,
		danger = false,
		flush = false,
		children
	}: {
		title?: string;
		description?: string;
		actions?: Snippet;
		/** What's inside can't be undone. */
		danger?: boolean;
		/** Content without padding, e.g. a list running edge to edge. */
		flush?: boolean;
		children: Snippet;
	} = $props();

	const card = tv({
		slots: { root: panel({ class: 'min-w-0' }), body: 'p-4 sm:p-5' },
		variants: {
			danger: { true: { root: 'border-err/40' } },
			flush: { true: { root: 'overflow-hidden', body: 'overflow-x-auto p-0 sm:p-0' } }
		}
	});
	const s = $derived(card({ danger, flush }));
</script>

<section class={s.root()} aria-label={title}>
	{#if title || actions}
		<header
			class="flex flex-wrap items-start justify-between gap-3 border-b border-border px-4 py-3.5 sm:px-5"
		>
			<div class="min-w-0">
				{#if title}<h2 class="text-sm font-semibold">{title}</h2>{/if}
				{#if description}<p class="mt-0.5 text-xs text-muted">{description}</p>{/if}
			</div>
			{@render actions?.()}
		</header>
	{/if}
	<div class={s.body()}>{@render children()}</div>
</section>
