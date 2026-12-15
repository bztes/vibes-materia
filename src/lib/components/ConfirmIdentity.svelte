<!--
	"Confirm it's you" before a security change: with one of your passkeys or a code sent by email.
	The session counts as confirmed for 10 minutes.
-->
<script lang="ts">
	import { startAuthentication } from '@simplewebauthn/browser';
	import Fingerprint from '@lucide/svelte/icons/fingerprint';
	import Mail from '@lucide/svelte/icons/mail';
	import ShieldCheck from '@lucide/svelte/icons/shield-check';
	import { confirmWithCode, sendConfirmCode } from '#lib/remote/auth.remote.ts';
	import {
		finishPasskeyConfirm,
		getPasskeys,
		startPasskeyConfirm
	} from '#lib/remote/passkey.remote.ts';
	import { passkeyError } from '#lib/passkey.ts';
	import { Button, Field, Input, Notice } from '#lib/ui/index.ts';

	let { onconfirmed, oncancel }: { onconfirmed: () => void; oncancel: () => void } = $props();

	/** Offer "Use a passkey" (the user has one). */
	const passkey = $derived((await getPasskeys()).length > 0);

	let busy = $state<'passkey' | 'send' | 'code' | null>(null);
	let message = $state('');
	let sentVia = $state<'email' | 'log' | null>(null);
	let code = $state('');

	async function run(kind: NonNullable<typeof busy>, action: () => Promise<void>) {
		busy = kind;
		message = '';
		try {
			await action();
		} catch (e) {
			message = passkeyError(e) ?? '';
		} finally {
			busy = null;
		}
	}

	const withPasskey = () =>
		run('passkey', async () => {
			const optionsJSON = await startPasskeyConfirm();
			const response = await startAuthentication({ optionsJSON });
			await finishPasskeyConfirm(response);
			onconfirmed();
		});

	const sendCode = () =>
		run('send', async () => {
			sentVia = (await sendConfirmCode()).via;
			code = '';
		});

	function checkCode(e: SubmitEvent) {
		e.preventDefault();
		void run('code', async () => {
			await confirmWithCode(code);
			onconfirmed();
		});
	}
</script>

<div class="grid gap-4">
	<p class="m-0 text-sm text-muted">
		For your safety, confirm it’s you first. You won’t be asked again for 10 minutes.
	</p>

	{#if sentVia}
		<form class="grid gap-4" onsubmit={checkCode}>
			<Field
				label="Code"
				id="confirm-code"
				help={sentVia === 'email'
					? 'We emailed you a 6-digit code.'
					: 'Materia can’t send email, so the code is in the server log.'}
			>
				<Input
					id="confirm-code"
					bind:value={code}
					autocomplete="one-time-code"
					inputmode="numeric"
					placeholder="123456"
					maxlength={7}
					mono
					class="tracking-widest"
					required
				/>
			</Field>
			{#if message}<Notice tone="err">{message}</Notice>{/if}
			<div class="flex justify-end gap-2">
				<Button variant="ghost" disabled={busy === 'send'} onclick={sendCode}
					>Send a new code</Button
				>
				<Button type="submit" variant="primary" disabled={busy === 'code'}
					><ShieldCheck size={15} />Confirm</Button
				>
			</div>
		</form>
	{:else}
		<div class="grid gap-2">
			{#if passkey}
				<Button variant="primary" disabled={busy === 'passkey'} onclick={withPasskey}
					><Fingerprint size={15} />Use a passkey</Button
				>
			{/if}
			<Button
				variant={passkey ? 'secondary' : 'primary'}
				disabled={busy === 'send'}
				onclick={sendCode}><Mail size={15} />Email me a code</Button
			>
		</div>
		{#if message}<Notice tone="err">{message}</Notice>{/if}
		<div class="flex justify-end">
			<Button variant="ghost" onclick={oncancel}>Cancel</Button>
		</div>
	{/if}
</div>
