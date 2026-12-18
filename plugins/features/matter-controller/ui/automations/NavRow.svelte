<!--
  One line of a dialog's overview (in a `list`): an icon, what it is and its value, a chevron; a tap
  opens its screen. Without a value the placeholder shows, with `warn` as something still to do.
  Without `onclick` a plain line, with `trailing` (e.g. a button) in place of the chevron.
-->
<script lang="ts">
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import type { Component, Snippet } from 'svelte';

	let {
		label,
		value,
		placeholder,
		warn = false,
		icon: Icon,
		onclick,
		children,
		trailing
	}: {
		label?: string;
		value?: string;
		placeholder?: string;
		/** The placeholder is something to fill in. */
		warn?: boolean;
		// eslint-disable-next-line @typescript-eslint/no-explicit-any
		icon?: Component<any>;
		onclick?: () => void;
		/** Instead of the value, e.g. details in lines of their own. */
		children?: Snippet;
		/** At the end, instead of the chevron. */
		trailing?: Snippet;
	} = $props();
</script>

<svelte:element
	this={onclick ? 'button' : 'div'}
	type={onclick ? 'button' : undefined}
	role={onclick ? undefined : 'group'}
	class={[
		'flex min-h-14 w-full items-center gap-3 px-3 py-2 text-left',
		onclick &&
			'cursor-pointer transition-colors hover:bg-surface-2/60 focus-visible:bg-surface-2/60 focus-visible:outline-none'
	]}
	{onclick}
>
	{#if Icon}
		<span class="grid size-8 shrink-0 place-items-center rounded-full bg-accent-soft text-accent"
			><Icon size={16} /></span
		>
	{/if}
	<span class="grid min-w-0 flex-1 gap-0.5">
		{#if label}<span class="text-xs text-muted">{label}</span>{/if}
		{#if children}
			{@render children()}
		{:else if value}
			<span class="text-sm font-medium">{value}</span>
		{:else}
			<span class={['text-sm', warn ? 'text-warn' : 'text-muted']}>{placeholder}</span>
		{/if}
	</span>
	{#if trailing}
		{@render trailing()}
	{:else if onclick}
		<ChevronRight size={18} class="shrink-0 text-muted" />
	{/if}
</svelte:element>
