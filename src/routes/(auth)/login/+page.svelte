<script lang="ts">
	import { LinkRequest, PasskeyLogin } from '@bztes/vibes-pwdless/client';
	import Fingerprint from '@lucide/svelte/icons/fingerprint';
	import Mail from '@lucide/svelte/icons/mail';
	import { page } from '$app/state';
	import { resolve } from '$app/paths';
	import {
		finishPasskeyLogin,
		getSignUp,
		requestLoginLink,
		signUp,
		startPasskeyLogin
	} from '#lib/remote/auth.remote.ts';
	import { authMessages } from '#lib/auth-messages.ts';
	import { Button, Field, Input, Notice } from '#lib/ui/index.ts';
	import CheckInbox from '../CheckInbox.svelte';

	const status = $derived(await getSignUp());
	const to = $derived(page.url.searchParams.get('to') ?? '');
	const { username } = requestLoginLink.fields;
	/** The "check your inbox" note after a link went out. */
	const link = new LinkRequest(requestLoginLink);
	const passkey = new PasskeyLogin(
		{ startPasskeyLogin, finishPasskeyLogin },
		{ to: () => to, messages: authMessages }
	);

	// the browser's passkey suggestions in the email field
	$effect(() => {
		if (status.first || link.sent) return;
		return passkey.autofill();
	});
</script>

<svelte:head><title>{status.first ? 'Set up' : 'Sign in'} – Materia</title></svelte:head>

{#if status.first}
	{const { name, email: newEmail } = $derived(signUp.fields)}
	<h1 class="mt-0 mb-1 text-lg font-semibold">Create the admin account</h1>
	<p class="mt-0 mb-4 text-sm text-muted">
		There’s no account yet. This one manages users and build runners; sign-up closes after it.
	</p>
	<form {...signUp} class="grid gap-4">
		<Field label="Name" id="name" error={name.issues()?.[0]?.message}>
			<Input id="name" autocomplete="name" invalid={!!name.issues()} {...name.as('text')} />
		</Field>
		<Field
			label="Email"
			id="email"
			help="Sign-in links go here. Add a passkey next to sign in without one."
			error={newEmail.issues()?.[0]?.message}
		>
			<Input
				id="email"
				autocomplete="email"
				invalid={!!newEmail.issues()}
				{...newEmail.as('email')}
			/>
		</Field>
		{#each signUp.fields.allIssues()?.filter((i) => !i.path?.length) ?? [] as issue (issue.message)}
			<p class="m-0 text-sm text-err">{issue.message}</p>
		{/each}
		<Button type="submit" variant="primary" disabled={!!signUp.pending}>
			Create admin account
		</Button>
	</form>
{:else if link.sent}
	<CheckInbox via={link.sent} onback={link.reset} />
{:else}
	<h1 class="mt-0 mb-5 text-lg font-semibold">Sign in</h1>
	<form {...requestLoginLink} class="grid gap-4">
		<input {...requestLoginLink.fields.to.as('hidden', to)} />
		<Field label="Email" id="email" error={username.issues()?.[0]?.message}>
			<Input
				id="email"
				autocomplete="username webauthn"
				required
				invalid={!!username.issues()}
				{...username.as('email')}
			/>
		</Field>
		{#each requestLoginLink.fields
			.allIssues()
			?.filter((i) => !i.path?.length) ?? [] as issue (issue.message)}
			<p class="m-0 text-sm text-err">{issue.message}</p>
		{/each}
		<Button type="submit" variant="primary" disabled={!!requestLoginLink.pending}>
			<Mail size={15} />Email me a sign-in link
		</Button>
	</form>
	{#if passkey.supported}
		<div class="mt-3 grid gap-3">
			{#if passkey.error}<Notice tone="err">{passkey.error}</Notice>{/if}
			<Button disabled={passkey.pending} onclick={passkey.login}>
				<Fingerprint size={15} />Sign in with a passkey
			</Button>
		</div>
	{/if}
	{#if status.open}
		<p class="mt-4 mb-0 text-center text-sm text-muted">
			No account? <a href={resolve('/(auth)/signup')}>Create one</a>
		</p>
	{/if}
{/if}
