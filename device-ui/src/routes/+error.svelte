<!-- Instead of the page: not logged in (the page's address stays, it shows once logged in), the device can't be reached, or there is no such page. -->
<script lang="ts">
	import { page } from '$app/state';
	import { Notice } from '#sdk/device-ui';
	import LoginForm from '#device-ui/lib/LoginForm.svelte';
	import Retry from '#device-ui/lib/Retry.svelte';
</script>

{#if page.status === 401}
	<LoginForm />
{:else if page.status === 503}
	<Retry />
{:else}
	<div class="mx-auto mt-12 grid max-w-xs gap-4 text-center">
		<Notice tone="warn">
			{page.status === 404 ? 'There is no such page.' : page.error?.message}
		</Notice>
		<a href="#/" class="text-sm font-medium text-accent hover:underline">Back to the start</a>
	</div>
{/if}
