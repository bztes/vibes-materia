<!--
  A row of a card: an icon, what it is and a line about it (`children`), and its button (`action`).
  With `onclick` the whole row is the button.
-->
<script lang="ts">
	import type { Component, Snippet } from 'svelte';
	import IconTile from './IconTile.svelte';

	let {
		icon: Icon,
		title,
		tone = 'neutral',
		disabled = false,
		onclick,
		children,
		action
	}: {
		icon: Component<{ size?: number }>;
		title: string;
		/** `err`: it ends or deletes something. */
		tone?: 'neutral' | 'ok' | 'err';
		disabled?: boolean;
		onclick?: () => void;
		children?: Snippet;
		action?: Snippet;
	} = $props();
</script>

<svelte:element
	this={onclick ? 'button' : 'div'}
	type={onclick ? 'button' : undefined}
	role={onclick ? undefined : 'group'}
	disabled={onclick ? disabled : undefined}
	class={[
		'flex w-full flex-wrap items-center gap-3 px-4 py-3.5 text-left sm:px-5',
		onclick && 'cursor-pointer transition-colors disabled:opacity-50',
		onclick && (tone === 'err' ? 'hover:bg-err-soft' : 'hover:bg-surface-2')
	]}
	{onclick}
>
	<IconTile {tone}><Icon size={18} /></IconTile>
	<span class="grid min-w-0 flex-1">
		<span class={['text-sm font-medium', tone === 'err' && 'text-err']}>{title}</span>
		{#if children}<span class="text-sm text-muted">{@render children()}</span>{/if}
	</span>
	{@render action?.()}
</svelte:element>
