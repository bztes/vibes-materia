<!-- A widget's card: title (or what's inside puts there, `cardHeader`), actions, content. -->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import { tv } from 'tailwind-variants';
	import { provideCardHeader } from './card-header.svelte';
	import { panel } from './Panel.svelte';
	import { sectionTitle } from './SectionTitle.svelte';

	let {
		title,
		wide = false,
		actions,
		children
	}: {
		title: string;
		wide?: boolean;
		/** At the end of the header, unless what's inside fills it (`cardHeader`). */
		actions?: Snippet;
		children: Snippet;
	} = $props();

	const card = tv({
		slots: {
			root: panel({ class: 'min-w-0 p-4' }),
			header: 'mb-3 flex min-h-5 items-center gap-2',
			heading: 'min-w-0 flex-1'
		},
		variants: {
			wide: { true: { root: 'sm:col-span-2' } },
			custom: {
				true: { heading: 'text-base font-normal' },
				false: { heading: sectionTitle({ class: 'truncate' }) }
			}
		}
	});
	const header = provideCardHeader();
	const s = $derived(card({ wide, custom: !!header.title }));
</script>

<section class={s.root()}>
	<div class={s.header()}>
		<h2 class={s.heading()}>
			{#if header.title}{@render header.title()}{:else}{title}{/if}
		</h2>
		{@render (header.actions ?? actions)?.()}
	</div>
	{@render children()}
</section>
