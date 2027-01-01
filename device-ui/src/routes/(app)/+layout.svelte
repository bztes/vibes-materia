<script lang="ts">
	import { onUnauthorized } from '#sdk/device-ui';
	import { forget } from '#device-ui/lib/auth.ts';
	import type { LayoutProps } from './$types';

	let { children }: LayoutProps = $props();

	// The session ended meanwhile, e.g. logged out from another device.
	$effect(() => onUnauthorized(forget));
</script>

{@render children()}
