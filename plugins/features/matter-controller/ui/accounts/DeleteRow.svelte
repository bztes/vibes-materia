<!-- A settings page's "Delete …" row: what happens (`children`), and a button that asks first. -->
<script lang="ts">
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import { Button, ConfirmDialog, SettingRow } from '#sdk/device-ui';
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

<SettingRow icon={Trash2} {title} tone="err" {children}>
	{#snippet action()}
		<Button class="text-err max-sm:w-full" disabled={busy} onclick={() => (open = true)}>
			Delete…
		</Button>
		<ConfirmDialog bind:open title={question} confirm="Delete" {onconfirm}>
			{@render children()}
		</ConfirmDialog>
	{/snippet}
</SettingRow>
