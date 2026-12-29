<!-- A row of a settings page for something done right away: what it does (`children`) and its button (`action`). -->
<script lang="ts">
	import type { Component, Snippet } from 'svelte';

	let {
		icon: Icon,
		title,
		danger = false,
		children,
		action
	}: {
		icon: Component<{ size?: number; class?: string }>;
		title: string;
		danger?: boolean;
		children: Snippet;
		action: Snippet;
	} = $props();
</script>

<div class="flex flex-wrap items-center gap-3 px-4 py-3.5 sm:px-5">
	<Icon size={18} class="shrink-0 {danger ? 'text-err' : 'text-muted'}" />
	<span class="grid min-w-0 flex-1">
		<span class={['text-sm font-medium', danger && 'text-err']}>{title}</span>
		<span class="text-sm text-muted">{@render children()}</span>
	</span>
	{@render action()}
</div>
