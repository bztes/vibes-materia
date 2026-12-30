<!-- The text of a list row: a name (`children` beside it, e.g. badges) and a line under it. -->
<script lang="ts">
	import type { Snippet } from 'svelte';

	let {
		name,
		detail,
		warn = false,
		children
	}: {
		name: string;
		detail?: string;
		/** The line under it is a warning. */
		warn?: boolean;
		children?: Snippet;
	} = $props();
</script>

<span class="grid min-w-0 flex-1 gap-0.5">
	{#if children}
		<span class="flex min-w-0 flex-wrap items-center gap-x-2 gap-y-1">
			<span class="truncate text-sm font-medium">{name}</span>
			{@render children()}
		</span>
	{:else}
		<span class="truncate text-sm font-medium">{name}</span>
	{/if}
	{#if detail}
		<span class={['truncate text-xs', warn ? 'text-warn' : 'text-muted']}>{detail}</span>
	{/if}
</span>
