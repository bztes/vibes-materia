<!-- A dialog screen's question and a line on it. -->
<script lang="ts">
	let { text, hint }: { text: string; hint?: string } = $props();
</script>

<div class="grid gap-1 text-center">
	<h3 class="m-0 text-lg font-semibold">{text}</h3>
	{#if hint}<p class="m-0 text-sm text-muted">{hint}</p>{/if}
</div>
