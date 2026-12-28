<!--
  Asks before something that can't be undone: a small modal (native `<dialog>`, also over another
  dialog) with the title, what happens (`children`), Cancel and the action. Either closes it, as
  does Back (it is a history entry while open).
  With `label`, it brings its own trigger: a red link button, e.g. "Delete scene…".
-->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import Button from './Button.svelte';
	import { openLayer } from './layers';

	let {
		open = $bindable(false),
		title,
		confirm,
		children,
		label,
		disabled = false,
		onconfirm
	}: {
		open?: boolean;
		/** A link button that opens it. */
		label?: string;
		disabled?: boolean;
		/** The question, e.g. "Delete Kitchen?". */
		title: string;
		/** The action's button, e.g. "Delete". */
		confirm: string;
		/** What happens. */
		children?: Snippet;
		onconfirm: () => void;
	} = $props();

	const id = $props.id();
	let el = $state<HTMLDialogElement>();

	$effect(() => {
		if (!el) return;
		if (open && !el.open) el.showModal();
		else if (!open && el.open) el.close();
	});

	// Open, it is a history entry: Back closes it, closing it otherwise takes the entry off.
	$effect(() => {
		if (open) return openLayer(() => (open = false));
	});
</script>

{#if label}
	<div class="grid justify-items-start pt-1 text-sm">
		<Button variant="link" class="text-err" {disabled} onclick={() => (open = true)}>
			{label}
		</Button>
	</div>
{/if}

<!-- A click on the backdrop lands on the dialog element itself. -->
<dialog
	bind:this={el}
	role="alertdialog"
	aria-labelledby="{id}-title"
	class="m-auto w-[calc(100%-2rem)] max-w-sm overflow-hidden rounded-card border border-border bg-surface p-0 text-fg shadow-xl backdrop:bg-black/40 backdrop:backdrop-blur-sm"
	onclose={() => (open = false)}
	onclick={(e) => e.target === el && (open = false)}
>
	{#if open}
		<div class="grid gap-2 p-4">
			<h2 id="{id}-title" class="m-0 text-base font-semibold">{title}</h2>
			{#if children}<div class="text-sm text-muted">{@render children()}</div>{/if}
		</div>
		<footer class="flex justify-end gap-2 border-t border-border bg-surface-2/50 px-4 py-3">
			<Button variant="ghost" onclick={() => (open = false)}>Cancel</Button>
			<Button
				variant="danger"
				onclick={() => {
					open = false;
					onconfirm();
				}}
			>
				{confirm}
			</Button>
		</footer>
	{/if}
</dialog>
