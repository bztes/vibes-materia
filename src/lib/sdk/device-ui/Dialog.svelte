<!--
  A modal dialog (native `<dialog>`), filling the screen below sm (its body a flex column there, for content to grow with `flex-1`): content is only rendered while open, so forms start fresh.
  With `onsubmit`, body and footer are one form – the footer's submit button sends it. With
  `submit` too, a GNOME-style header bar instead: Cancel, the title, the submit button – no footer
  needed (a destructive action goes at the end of the content).
  Otherwise the same grey header bar with the close button on the right. `actions`: small icon
  buttons on its left (after Cancel in the header bar with a submit button). With `onback` (a
  screen inside the dialog) a Back button takes Cancel's place.
  With `tabs`, a tab strip under the title: wrap each tab's content in `DialogTab`. All tabs stay
  rendered (hidden), so one Save sends them all; a field that fails validation shows its tab.
  While open it is a history entry of its own: Back closes it.
-->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import X from '@lucide/svelte/icons/x';
	import Button from './Button.svelte';
	import type { Snippet } from 'svelte';
	import { tv } from 'tailwind-variants';
	import { blockCardHeader } from './card-header.svelte';
	import { provideDialogTab, type DialogTabDef } from './dialog-tab.svelte';
	import { openLayer } from './layers';

	let {
		open = $bindable(false),
		title,
		wide = false,
		children,
		footer,
		actions,
		onsubmit,
		onclose,
		submit,
		submitDisabled = false,
		cancel = 'Cancel',
		tabs,
		tab = $bindable(),
		onback
	}: {
		open?: boolean;
		title: string;
		wide?: boolean;
		children: Snippet;
		footer?: Snippet;
		/** Icon buttons in the header (not with `submit`). */
		actions?: Snippet;
		onsubmit?: () => void;
		onclose?: () => void;
		/** With `onsubmit`: the label of the submit button in the header bar, e.g. "Save". */
		submit?: string;
		submitDisabled?: boolean;
		/** The header bar's button that closes without saving. */
		cancel?: string;
		/** Shown when there are two or more. */
		tabs?: DialogTabDef[];
		/** The tab shown. Closing resets it: the next open shows the first, or the one set with it. */
		tab?: string;
		/** A screen inside the dialog: Back (left) instead of Cancel, back to where it came from. */
		onback?: () => void;
	} = $props();

	const shownTabs = $derived(tabs && tabs.length > 1 ? tabs : undefined);
	const shownTab = $derived(shownTabs && (tab ?? shownTabs[0].id));
	provideDialogTab(() => shownTab);

	blockCardHeader();

	let el = $state<HTMLDialogElement>();

	$effect(() => {
		if (!el) return;
		if (open) {
			if (!el.open) el.showModal();
			return;
		}
		tab = undefined;
		if (el.open) el.close();
	});

	// Open, it is a history entry: Back closes it, closing it otherwise takes the entry off.
	$effect(() => {
		if (open) return openLayer(closed);
	});

	function closed() {
		if (!open) return;
		open = false;
		onclose?.();
	}

	/** A field of a hidden tab failed validation: show its tab and the browser's message there. */
	function invalid(e: Event) {
		const panel = (e.target as HTMLElement).closest<HTMLElement>('[data-dialog-tab]');
		const id = panel?.dataset.dialogTab;
		if (!id || id === shownTab) return;
		tab = id;
		const form = e.currentTarget as HTMLFormElement;
		requestAnimationFrame(() => form.reportValidity());
	}

	const dialog = tv({
		base: 'm-auto max-h-[calc(100dvh-2rem)] w-[calc(100%-2rem)] max-w-lg overflow-hidden rounded-card border border-border bg-surface p-0 text-fg shadow-xl backdrop:bg-black/40 backdrop:backdrop-blur-sm max-sm:h-dvh max-sm:max-h-none max-sm:w-full max-sm:max-w-none max-sm:rounded-none max-sm:border-0',
		variants: { wide: { true: 'max-w-2xl' } }
	});
</script>

{#snippet body()}
	<header
		class="grid grid-cols-[1fr_auto_1fr] items-center gap-2 border-b border-border bg-surface-2/50 px-2 py-2"
	>
		<div class="flex items-center gap-1 justify-self-start">
			{#if onback}
				<Button variant="ghost" class="gap-0.5 pl-1.5" onclick={onback}>
					<ChevronLeft size={18} />Back
				</Button>
			{:else if submit && onsubmit}
				<Button variant="ghost" onclick={closed}>{cancel}</Button>
			{/if}
			{@render actions?.()}
		</div>
		<h2 class="m-0 min-w-0 truncate text-center text-base font-semibold">{title}</h2>
		{#if submit && onsubmit}
			<Button variant="primary" type="submit" class="justify-self-end" disabled={submitDisabled}>
				{submit}
			</Button>
		{:else}
			<Button
				variant="ghost"
				size="icon"
				class="justify-self-end text-muted hover:text-fg"
				aria-label="Close"
				onclick={closed}
			>
				<X size={18} />
			</Button>
		{/if}
	</header>
	{#if shownTabs}
		<!-- The strip overlaps the border (not its tabs: they'd overflow it and scroll vertically). -->
		<div class="border-b border-border">
			<div role="tablist" class="-mb-px flex justify-center gap-1 overflow-x-auto px-2">
				{#each shownTabs as t (t.id)}
					{const active = $derived(t.id === shownTab)}
					<button
						type="button"
						role="tab"
						aria-selected={active}
						class={[
							'flex shrink-0 items-center gap-1.5 border-b-2 px-3 py-2 text-sm font-medium transition-colors',
							active ? 'border-accent text-fg' : 'border-transparent text-muted hover:text-fg'
						]}
						onclick={() => (tab = t.id)}
					>
						{#if t.icon}<t.icon size={15} />{/if}{t.label}
					</button>
				{/each}
			</div>
		</div>
	{/if}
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
				oninvalidcapture={invalid}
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
