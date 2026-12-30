<!-- The top of an account's or group's page: avatar, name, badges (`children`). -->
<script lang="ts">
	import type { Snippet } from 'svelte';
	import { Avatar } from '#sdk/device-ui';

	let {
		name,
		title,
		group = false,
		children
	}: {
		/** As typed so far, for the avatar. */
		name: string;
		title: string;
		group?: boolean;
		children: Snippet;
	} = $props();
</script>

<header class="flex items-center gap-3">
	<Avatar {name} size="lg" {group} />
	<div class="grid min-w-0 gap-1">
		<h2 class="truncate text-xl font-semibold tracking-tight">{title}</h2>
		<div class="flex flex-wrap items-center gap-1.5">{@render children()}</div>
	</div>
</header>
