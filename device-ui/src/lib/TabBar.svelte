<!--
  The pages on phones: icons in a capsule floating above the page, translucent, as iOS's tab bar.
  It holds five: past that, four and "More" with the rest.
-->
<script lang="ts">
	import Ellipsis from '@lucide/svelte/icons/ellipsis';
	import { MenuItem, Popover } from '#sdk/device-ui';
	import type { VisiblePage } from './types';

	let { pages, current }: { pages: VisiblePage[]; current: VisiblePage | undefined } = $props();

	const shown = $derived(pages.length > 5 ? pages.slice(0, 4) : pages);
	const more = $derived(pages.slice(shown.length));
	const inMore = $derived(more.some((p) => p.id === current?.id));

	let open = $state(false);
	let anchor = $state<HTMLElement>();

	const item = (here: boolean) => [
		'grid h-11 w-14 cursor-pointer place-items-center rounded-full font-semibold transition-colors',
		here ? 'bg-accent-soft text-accent' : 'text-muted active:bg-surface-2'
	];
</script>

<nav
	class="absolute inset-x-0 bottom-0 z-20 flex justify-center px-4 pb-[max(1rem,env(safe-area-inset-bottom))] md:hidden"
	aria-label="Pages"
>
	<div
		class="flex max-w-full gap-1 rounded-full border border-border bg-surface/80 p-1 shadow-popover backdrop-blur-xl backdrop-saturate-150"
	>
		{#each shown as page (page.id)}
			{const here = $derived(page.id === current?.id)}
			<a
				href="#{page.path}"
				aria-current={here ? 'page' : undefined}
				aria-label={page.title}
				title={page.title}
				class={item(here)}
			>
				{#if page.icon}
					<page.icon size={22} strokeWidth={here ? 2.25 : 1.75} />
				{:else}
					{page.title.slice(0, 1).toUpperCase()}
				{/if}
			</a>
		{/each}
		{#if more.length}
			<div class="flex" bind:this={anchor}>
				<button
					type="button"
					class={item(inMore)}
					aria-label="More"
					title="More"
					aria-haspopup="menu"
					aria-expanded={open}
					onclick={() => (open = !open)}
				>
					<Ellipsis size={22} strokeWidth={inMore ? 2.25 : 1.75} />
				</button>
			</div>
			<Popover bind:open {anchor} title="More" class="w-56 p-1">
				<div role="menu" tabindex="-1" class="grid gap-0.5">
					{#each more as page (page.id)}
						<MenuItem href="#{page.path}" current={page.id === current?.id}>
							{#if page.icon}<page.icon size={16} class="shrink-0" />{/if}
							<span class="truncate">{page.title}</span>
						</MenuItem>
					{/each}
				</div>
			</Popover>
		{/if}
	</div>
</nav>
