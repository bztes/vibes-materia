<!-- Over a page's content: back to the page it belongs to. -->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import type { Snippet } from 'svelte';

	let { href, children }: { href: string; children: Snippet } = $props();
</script>

<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
<a
	{href}
	class="-ml-1 flex w-fit items-center gap-1 rounded text-sm font-medium text-muted hover:text-fg"
>
	<ChevronLeft size={16} />
	{@render children()}
</a>
<!-- eslint-enable svelte/no-navigation-without-resolve -->
