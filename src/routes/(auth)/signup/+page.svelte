<script lang="ts">
	import { page } from '$app/state';
	import { resolve } from '$app/paths';
	import { getSignUp, signUp } from '#lib/remote/auth.remote.ts';
	import { Button, Field, Input, Notice } from '#lib/ui/index.ts';
	import CheckInbox from '../CheckInbox.svelte';

	const status = $derived(await getSignUp());
	const to = $derived(page.url.searchParams.get('to') ?? '');
	const { name, email } = signUp.fields;
	let sent = $state<'email' | 'log' | null>(null);
</script>

<svelte:head><title>Create account – Materia</title></svelte:head>

{#if sent}
	<CheckInbox via={sent} onback={() => (sent = null)} />
{:else}
	<h1 class="mt-0 mb-1 text-lg font-semibold">
		{status.first ? 'Create the admin account' : 'Create an account'}
	</h1>
	{#if !status.first}
		<p class="mt-0 mb-4 text-sm text-muted">
			We email you a sign-in link. Add a passkey next to sign in without one.
		</p>
	{/if}

	{#if !status.open}
		<div class="mt-4">
			<Notice tone="warn">Sign-up is closed. Ask an admin for an account.</Notice>
		</div>
	{:else}
		<form
			{...signUp.enhance(async ({ submit }) => {
				if (await submit()) sent = signUp.result?.via ?? null;
			})}
			class="mt-4 grid gap-4"
		>
			<input {...signUp.fields.to.as('hidden', to)} />
			<Field label="Name" id="name" error={name.issues()?.[0]?.message}>
				<Input id="name" autocomplete="name" invalid={!!name.issues()} {...name.as('text')} />
			</Field>
			<Field label="Email" id="email" error={email.issues()?.[0]?.message}>
				<Input id="email" autocomplete="email" invalid={!!email.issues()} {...email.as('email')} />
			</Field>
			{#each signUp.fields
				.allIssues()
				?.filter((i) => !i.path?.length) ?? [] as issue (issue.message)}
				<p class="m-0 text-sm text-err">{issue.message}</p>
			{/each}
			<Button type="submit" variant="primary" disabled={!!signUp.pending}>Create account</Button>
		</form>
	{/if}
	<p class="mt-4 mb-0 text-center text-sm text-muted">
		Have an account? <a href={resolve('/(auth)/login')}>Sign in</a>
	</p>
{/if}
