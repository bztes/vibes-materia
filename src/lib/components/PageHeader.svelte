<!-- The top of a page: title and tabs; a device's or firmware's also back, its icon, a line about it (`children`), its state and main action (`actions`). -->
<script lang="ts">
	import ArrowLeft from '@lucide/svelte/icons/arrow-left';
	import Cpu from '@lucide/svelte/icons/cpu';
	import Router from '@lucide/svelte/icons/router';
	import type { ComponentProps, Snippet } from 'svelte';
	import type { DeviceKind } from '#sdk';
	import { IconTile, Tabs } from '#lib/ui/index.ts';

	let {
		title,
		tabs,
		tab = '',
		back,
		kind,
		actions,
		children
	}: {
		title: string;
		tabs?: ComponentProps<typeof Tabs>['tabs'];
		tab?: string;
		back?: { href: string; label: string };
		kind?: DeviceKind;
		actions?: Snippet;
		children?: Snippet;
	} = $props();
</script>

<div class="border-b border-border bg-surface">
	<div class="mx-auto grid max-w-7xl gap-4 px-4 pt-5 sm:px-6">
		{#if back}
			<!-- eslint-disable svelte/no-navigation-without-resolve -- callers pass resolved hrefs -->
			<a href={back.href} class="flex w-fit items-center gap-1 text-xs text-muted hover:text-fg">
				<ArrowLeft size={14} />{back.label}
			</a>
			<!-- eslint-enable svelte/no-navigation-without-resolve -->
		{/if}
		<div class="flex flex-wrap items-center gap-4">
			{#if kind}
				<IconTile size="xl" tone={kind === 'hub' ? 'solid' : 'accent'}>
					{#if kind === 'hub'}<Router size={22} />{:else}<Cpu size={22} />{/if}
				</IconTile>
			{/if}
			<div class="min-w-0">
				<h1 class="truncate text-xl font-semibold tracking-tight">{title}</h1>
				{#if children}<div class="text-xs text-muted">{@render children()}</div>{/if}
			</div>
			{#if actions}
				<div class="ml-auto flex items-center gap-3 text-xs">{@render actions()}</div>
			{/if}
		</div>
		{#if tabs}<Tabs {tabs} current={tab} />{:else}<div class="pb-1"></div>{/if}
	</div>
</div>
