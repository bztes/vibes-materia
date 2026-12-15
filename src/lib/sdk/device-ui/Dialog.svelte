<!--
  A modal dialog (native `<dialog>`), filling the screen below sm (its body a flex column there, for content to grow with `flex-1`): content is only rendered while open, so forms start fresh.
  With `onsubmit`, body and footer are one form – the footer's submit button sends it.
-->
<script lang="ts">
	import X from '@lucide/svelte/icons/x';
	import Button from './Button.svelte';
	import type { Snippet } from 'svelte';
	import { tv } from 'tailwind-variants';
	import { blockCardHeader } from './card-header.svelte';

	let {
		open = $bindable(false),
		title,
		wide = false,
		children,
		footer,
		onsubmit,
		onclose
	}: {
		open?: boolean;
		title: string;
		wide?: boolean;
		children: Snippet;
		footer?: Snippet;
		onsubmit?: () => void;
		onclose?: () => void;
	} = $props();

	blockCardHeader();

	let el = $state<HTMLDialogElement>();

	$effect(() => {
		if (!el) return;
		if (open && !el.open) el.showModal();
		else if (!open && el.open) el.close();
	});

	function closed() {
		if (!open) return;
		open = false;
		onclose?.();
	}

	const dialog = tv({
		base: 'm-auto max-h-[calc(100dvh-2rem)] w-[calc(100%-2rem)] max-w-lg overflow-hidden rounded-card border border-border bg-surface p-0 text-fg shadow-xl backdrop:bg-black/40 backdrop:backdrop-blur-sm max-sm:h-dvh max-sm:max-h-none max-sm:w-full max-sm:max-w-none max-sm:rounded-none max-sm:border-0',
		variants: { wide: { true: 'max-w-2xl' } }
	});
</script>

{#snippet body()}
	<header class="flex items-center gap-3 border-b border-border px-4 py-3">
		<h2 class="m-0 min-w-0 flex-1 truncate text-base font-semibold">{title}</h2>
		<Button
			variant="ghost"
			size="icon"
			class="text-muted hover:text-fg"
			aria-label="Close"
			onclick={closed}><X size={18} /></Button
		>
	</header>
	<div class="min-h-0 flex-1 overflow-y-auto p-4 max-sm:flex max-sm:flex-col">
		{@render children()}
	</div>
	{#if footer}
		<footer
			class="flex flex-wrap items-center gap-2 border-t border-border bg-surface-2/50 px-4 py-3"
		>
			{@render footer()}
		</footer>
	{/if}
{/snippet}

<!-- A click on the backdrop lands on the dialog element itself. -->
<dialog
	bind:this={el}
	class={dialog({ wide })}
	onclose={closed}
	onclick={(e) => e.target === el && closed()}
>
	{#if open}
		{#if onsubmit}
			<form
				class="flex max-h-[calc(100dvh-2rem)] flex-col max-sm:h-full max-sm:max-h-none"
				onsubmit={(e) => (e.preventDefault(), onsubmit())}
			>
				{@render body()}
			</form>
		{:else}
			<div class="flex max-h-[calc(100dvh-2rem)] flex-col max-sm:h-full max-sm:max-h-none">
				{@render body()}
			</div>
		{/if}
	{/if}
</dialog>

<style>
	/* The page behind a modal dialog doesn't scroll. */
	:global(html:has(dialog:modal)) {
		overflow: hidden;
	}
</style>
