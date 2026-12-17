<!-- One tab's content in a `Dialog` with `tabs`; kept rendered while hidden. -->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import { dialogTab } from './dialog-tab.svelte';

	let { id, class: cls, children }: { id: string; class?: string; children: Snippet } = $props();

	const current = dialogTab();
	const shown = $derived(!current || current() === undefined || current() === id);
</script>

<div role="tabpanel" data-dialog-tab={id} class={[shown ? cls : 'hidden']}>
	{@render children()}
</div>
