<!-- A settings page's "Delete …" row: what happens (`children`), and a button that asks first. -->
<script lang="ts">
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import { Button, ConfirmDialog } from '#sdk/device-ui';
	import type { Snippet } from 'svelte';

	let {
		title,
		question,
		busy,
		onconfirm,
		children
	}: {
		/** E.g. "Delete account". */
		title: string;
		/** E.g. "Delete anna?". */
		question: string;
		busy: boolean;
		onconfirm: () => void;
		children: Snippet;
	} = $props();

	let open = $state(false);
</script>

<div class="flex flex-wrap items-center gap-3 px-4 py-3.5 sm:px-5">
	<Trash2 size={18} class="shrink-0 text-err" />
	<span class="grid min-w-0 flex-1">
		<span class="text-sm font-medium text-err">{title}</span>
		<span class="text-sm text-muted">{@render children()}</span>
	</span>
	<Button class="text-err max-sm:w-full" disabled={busy} onclick={() => (open = true)}
		>Delete…</Button
	>
	<ConfirmDialog bind:open title={question} confirm="Delete" {onconfirm}>
		{@render children()}
	</ConfirmDialog>
</div>
