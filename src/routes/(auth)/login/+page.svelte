<script lang="ts">
	import { onMount } from 'svelte';
	import {
		browserSupportsWebAuthn,
		browserSupportsWebAuthnAutofill,
		sendSignal,
		startAuthentication
	} from '@simplewebauthn/browser';
	import Fingerprint from '@lucide/svelte/icons/fingerprint';
	import Mail from '@lucide/svelte/icons/mail';
	import { page } from '$app/state';
	import { resolve } from '$app/paths';
	import { getSignUp, requestLoginLink, signUp } from '#lib/remote/auth.remote.ts';
	import { finishPasskeyLogin, startPasskeyLogin } from '#lib/remote/passkey.remote.ts';
	import { passkeyError } from '#lib/passkey.ts';
	import { Button, Field, Input, Notice } from '#lib/ui/index.ts';
	import CheckInbox from '../CheckInbox.svelte';

	const status = $derived(await getSignUp());
	const to = $derived(page.url.searchParams.get('to') ?? '');
	const { email } = requestLoginLink.fields;
	/** How the last link went out; shows the "check your inbox" note. */
	let sent = $state<'email' | 'log' | null>(null);

	// --- passkeys ---
	let passkeysSupported = $state(false);
	let passkeyBusy = $state(false);
	let passkeyMessage = $state('');

	/**
	 * Signs in with a passkey. `autofill` waits quietly for one to be picked in the email field's
	 * suggestions; the button opens the browser's passkey dialog.
	 */
	async function passkeyLogin(autofill = false) {
		passkeyMessage = '';
		if (!autofill) passkeyBusy = true;
		let credentialID: string | undefined;
		try {
			const optionsJSON = await startPasskeyLogin();
			const response = await startAuthentication({ optionsJSON, useBrowserAutofill: autofill });
			credentialID = response.id;
			passkeyBusy = true;
			const { location } = await finishPasskeyLogin({ response, to: to || undefined });
			window.location.assign(location);
		} catch (e) {
			// an autofill request is cancelled whenever the button starts another one
			const message = passkeyError(e);
			if (message === 'unknown-passkey' && credentialID) {
				// removed here, but still saved on the device: let the device forget it
				void sendSignal({
					signalName: 'unknownCredential',
					rpID: window.location.hostname,
					credentialID
				}).catch(() => {});
				passkeyMessage = 'This passkey was removed from your account. Use a sign-in link.';
			} else if (message) passkeyMessage = message;
			passkeyBusy = false;
		}
	}

	onMount(() => {
		passkeysSupported = browserSupportsWebAuthn();
	});

	// the browser's passkey suggestions in the email field
	$effect(() => {
		if (status.first || sent) return;
		void browserSupportsWebAuthnAutofill().then((ok) => {
			if (ok) void passkeyLogin(true);
		});
	});
</script>

<svelte:head><title>{status.first ? 'Set up' : 'Sign in'} – Materia</title></svelte:head>

{#if status.first}
	{@const { name, email: newEmail } = signUp.fields}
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
		<Button type="submit" variant="primary" disabled={!!signUp.pending}>Create admin account</Button
		>
	</form>
{:else if sent}
	<CheckInbox via={sent} onback={() => (sent = null)} />
{:else}
	<h1 class="mt-0 mb-5 text-lg font-semibold">Sign in</h1>
	<form
		{...requestLoginLink.enhance(async ({ submit }) => {
			if (await submit()) sent = requestLoginLink.result?.via ?? null;
		})}
		class="grid gap-4"
	>
		<input {...requestLoginLink.fields.to.as('hidden', to)} />
		<Field label="Email" id="email" error={email.issues()?.[0]?.message}>
			<Input
				id="email"
				autocomplete="username webauthn"
				required
				invalid={!!email.issues()}
				{...email.as('email')}
			/>
		</Field>
		{#each requestLoginLink.fields
			.allIssues()
			?.filter((i) => !i.path?.length) ?? [] as issue (issue.message)}
			<p class="m-0 text-sm text-err">{issue.message}</p>
		{/each}
		<Button type="submit" variant="primary" disabled={!!requestLoginLink.pending}
			><Mail size={15} />Email me a sign-in link</Button
		>
	</form>
	{#if passkeysSupported}
		<div class="mt-3 grid gap-3">
			{#if passkeyMessage}<Notice tone="err">{passkeyMessage}</Notice>{/if}
			<Button disabled={passkeyBusy} onclick={() => passkeyLogin()}
				><Fingerprint size={15} />Sign in with a passkey</Button
			>
		</div>
	{/if}
	{#if status.open}
		<p class="mt-4 mb-0 text-center text-sm text-muted">
			No account? <a href={resolve('/(auth)/signup')}>Create one</a>
		</p>
	{/if}
{/if}
