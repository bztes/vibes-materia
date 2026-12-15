<script lang="ts">
	import LogIn from '@lucide/svelte/icons/log-in';
	import { page } from '$app/state';
	import { resolve } from '$app/paths';
	import { useLoginLink } from '#lib/remote/auth.remote.ts';
	import { Button } from '#lib/ui/index.ts';

	const token = $derived(page.url.searchParams.get('token') ?? '');
</script>

<svelte:head><title>Sign in – Materia</title></svelte:head>

<!-- a button instead of signing in right away: mail scanners open links too -->
<h1 class="mt-0 mb-1 text-lg font-semibold">Sign in</h1>
<p class="mt-0 mb-5 text-sm text-muted">Continue to sign in with your sign-in link.</p>
<form {...useLoginLink} class="grid gap-4">
	<input {...useLoginLink.fields.token.as('hidden', token)} />
	{#each useLoginLink.fields.allIssues() ?? [] as issue (issue.message)}
		<p class="m-0 text-sm text-err">{issue.message}</p>
	{/each}
	<Button type="submit" variant="primary" disabled={!!useLoginLink.pending}
		><LogIn size={15} />Sign in</Button
	>
</form>
<p class="mt-4 mb-0 text-center text-sm">
	<a href={resolve('/(auth)/login')}>Ask for a new link</a>
</p>
