<!-- The previews' own button, floating over every page: opens the list of stories. -->
<script lang="ts">
	import Menu from '@lucide/svelte/icons/menu';
	import { page } from '$app/state';
	import { stories, storyHref, storyOf } from './stories';

	const params = $derived(page.params as { page?: string; path?: string });
	const shown = $derived(params.page === 'components' ? storyOf(params.path ?? '') : undefined);

	let menu = $state<HTMLElement>();
	const close = () => menu?.hidePopover();

	/** `plugins/features/matter-controller` → "Matter controller". */
	const title = (dir: string) => {
		const name = dir.slice(dir.lastIndexOf('/') + 1).replaceAll('-', ' ');
		return name[0].toUpperCase() + name.slice(1);
	};

	const item = (here: boolean) => [
		'block rounded-lg px-3 py-2',
		here ? 'bg-accent-soft font-medium text-accent' : 'text-fg hover:bg-surface-2'
	];
</script>

<button
	type="button"
	popovertarget="story-menu"
	class="fixed bottom-4 left-4 z-50 grid size-11 cursor-pointer place-items-center rounded-full border border-border bg-surface text-fg shadow-popover hover:bg-surface-2"
	aria-label="Components"
	title="Components"
>
	<Menu size={20} />
</button>
<nav
	id="story-menu"
	popover="auto"
	bind:this={menu}
	class="fixed inset-auto bottom-18 left-4 max-h-[calc(100dvh-6rem)] w-[calc(100vw-2rem)] max-w-3xl overflow-y-auto rounded-card border border-border bg-surface font-sans text-sm text-fg shadow-popover"
	aria-label="Components"
>
	<div class="p-2">
		<a href="#/" class={item(params.page !== 'components')} onclick={close}>All pages</a>
	</div>
	{#each Object.entries(stories) as [dir, list] (dir)}
		<section class="border-t border-border p-2">
			<h2 class="px-3 py-2 text-base font-semibold" title={dir}>{title(dir)}</h2>
			<ul class="grid sm:grid-cols-2 md:grid-cols-3">
				{#each list as story (story.name)}
					<li>
						<a href={storyHref(dir, story.name)} class={item(story === shown)} onclick={close}>
							{story.name}
						</a>
					</li>
				{/each}
			</ul>
		</section>
	{/each}
</nav>
