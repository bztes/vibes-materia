<!--
  The "+" of a page header: always asks first what to add, as tiles in a dialog. What can't be
  added now stays there, disabled with its reason.
-->
<script lang="ts">
	import Plus from '@lucide/svelte/icons/plus';
	import type { Component } from 'svelte';
	import { Button, Dialog } from '#sdk/device-ui';

	interface Item {
		label: string;
		/** One line on what it is. */
		description: string;
		// eslint-disable-next-line @typescript-eslint/no-explicit-any
		icon: Component<any>;
		onclick: () => void;
		/** Why it can't be added now. */
		disabled?: string;
	}

	let { label = 'Add', items }: { label?: string; items: Item[] } = $props();

	let open = $state(false);
</script>

<Button
	size="icon"
	variant="ghost"
	class="text-muted hover:text-fg"
	aria-label={label}
	title={label}
	aria-haspopup="dialog"
	onclick={() => (open = true)}><Plus size={18} /></Button
>
<Dialog bind:open title={label}>
	<div class="grid grid-cols-[repeat(auto-fill,minmax(10rem,1fr))] gap-2">
		{#each items as item (item.label)}
			<button
				type="button"
				disabled={!!item.disabled}
				class="flex min-h-28 cursor-pointer flex-col items-start gap-2 rounded-xl border border-border bg-surface p-3 text-left transition-colors hover:border-accent/40 hover:bg-accent-soft/50 disabled:cursor-default disabled:opacity-50 disabled:hover:border-border disabled:hover:bg-surface"
				onclick={() => {
					open = false;
					item.onclick();
				}}
			>
				<span class="grid size-10 place-items-center rounded-full bg-accent-soft text-accent">
					<item.icon size={20} />
				</span>
				<span class="text-base font-semibold">{item.label}</span>
				<span class="text-xs text-muted">{item.disabled ?? item.description}</span>
			</button>
		{/each}
	</div>
</Dialog>
