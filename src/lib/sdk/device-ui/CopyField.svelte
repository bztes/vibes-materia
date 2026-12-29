<!-- A text to copy: a link, a token. Read-only, selected on focus, with a button. -->
<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import Copy from '@lucide/svelte/icons/copy';
	import Button from './Button.svelte';
	import Input from './Input.svelte';

	let { value, label }: { value: string; label: string } = $props();

	let field = $state<HTMLElement>();
	let copied = $state(false);

	async function copy() {
		// The clipboard API needs HTTPS, which a hub on the local network doesn't have.
		if (navigator.clipboard) await navigator.clipboard.writeText(value);
		else {
			field?.querySelector('input')?.select();
			if (!document.execCommand('copy')) return; // selected, to copy by hand
		}
		copied = true;
		setTimeout(() => (copied = false), 1500);
	}
</script>

<div class="flex gap-2" bind:this={field}>
	<Input
		readonly
		mono
		{value}
		aria-label={label}
		class="h-11 sm:h-9"
		onfocus={(e) => e.currentTarget.select()}
	/>
	<Button class="max-sm:h-11" onclick={copy}>
		{#if copied}<Check size={16} class="text-ok" />Copied{:else}<Copy size={16} />Copy{/if}
	</Button>
</div>
