<!--
  Around every page: the header (the device's name, the pages, actions the page's widgets put there
  (`pageHeader`), the user menu) and the popup host. As on Apple's platforms the pages are tabs:
  labels in the header's middle from md on, below it icons in a bar at the bottom (`TabBar`).
  Edge to edge (`viewport-fit=cover`), contents clear of notch and home bar.
-->
<script lang="ts">
	import { page } from '$app/state';
	import { PopupHost, providePageHeader } from '#sdk/device-ui';
	import '../app.css';
	import TabBar from '#device-ui/lib/TabBar.svelte';
	import UserMenu from '#device-ui/lib/UserMenu.svelte';
	import type { LayoutProps } from './$types';

	let { data, children }: LayoutProps = $props();

	/** Actions of the page's widgets, e.g. the dashboard's "+". */
	const pageHead = providePageHeader();

	const session = $derived(page.data.session);
	const current = $derived(page.data.current);
	const title = $derived(page.route.id === '/(app)/account' ? 'Account' : current?.title);
	/** The tabs, once there are pages to tell apart; those marked `menu` are in the user menu. */
	const tabs = $derived(page.data.pages?.filter((p) => !p.hidden && !p.menu) ?? []);
	const showTabs = $derived(tabs.length > 1);
	/** The header names the page after the device's name, except on the dashboard. */
	const titled = $derived(showTabs && !!title && current?.path !== '/');
	/** A tab shows the page's title from md on: the header needn't. */
	const tabbed = $derived(tabs.some((t) => t.id === current?.id));
</script>

<svelte:head><title>{data.device.name}</title></svelte:head>

<div class="relative flex h-dvh flex-col bg-bg font-sans text-fg antialiased">
	<header
		class="shrink-0 border-b border-border bg-surface pt-[env(safe-area-inset-top)] pr-[env(safe-area-inset-right)] pl-[env(safe-area-inset-left)]"
	>
		<div class="mx-auto flex h-14 max-w-6xl items-center gap-4 px-4 md:px-6">
			<div class="flex min-w-0 flex-1 items-center gap-2">
				<a href="#/" class={['shrink-0 font-semibold text-fg', titled && 'max-md:hidden']}>
					{data.device.name}
				</a>
				{#if titled}
					<h1
						class={[
							'flex min-w-0 items-center gap-2 text-base font-semibold',
							tabbed && 'md:hidden'
						]}
					>
						<span class="text-muted max-md:hidden" aria-hidden="true">/</span>
						<span class="truncate">{title}</span>
					</h1>
				{/if}
			</div>
			{#if showTabs}
				<nav
					class="flex shrink-0 gap-0.5 rounded-full bg-surface-2 p-1 max-md:hidden"
					aria-label="Pages"
				>
					{#each tabs as tab (tab.id)}
						{const here = $derived(tab.id === current?.id)}
						<a
							href="#{tab.path}"
							aria-current={here ? 'page' : undefined}
							class={[
								'rounded-full px-4 py-1.5 text-sm font-medium whitespace-nowrap',
								here ? 'bg-surface text-fg shadow-card' : 'text-muted hover:text-fg'
							]}
						>
							{tab.title}
						</a>
					{/each}
				</nav>
			{/if}
			<div class="flex flex-1 items-center justify-end gap-1">
				{#each pageHead.actions as action (action)}{@render action()}{/each}
				{#if session}<UserMenu {session} />{/if}
			</div>
		</div>
	</header>

	<main
		class="min-h-0 flex-1 overflow-y-auto pr-[env(safe-area-inset-right)] pb-[env(safe-area-inset-bottom)] pl-[env(safe-area-inset-left)]"
	>
		<!-- On phones the floating tab bar covers the foot: room to scroll past it. -->
		<div class={['mx-auto px-4 py-6', showTabs ? 'max-w-6xl max-md:pb-28 md:px-6' : 'max-w-5xl']}>
			{@render children()}
		</div>
	</main>

	{#if showTabs}<TabBar pages={tabs} {current} />{/if}
	<PopupHost />
</div>
