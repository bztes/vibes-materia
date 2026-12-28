<!--
	"Confirm it's you" before a security change: with one of your passkeys or a code sent by email.
	The session counts as confirmed for 10 minutes.
-->
<script lang="ts">
	import { ConfirmIdentity } from '@bztes/vibes-pwdless/client';
	import Fingerprint from '@lucide/svelte/icons/fingerprint';
	import Mail from '@lucide/svelte/icons/mail';
	import ShieldCheck from '@lucide/svelte/icons/shield-check';
	import {
		confirmWithCode,
		finishPasskeyConfirm,
		getPasskeys,
		sendConfirmCode,
		startPasskeyConfirm
	} from '#lib/remote/auth.remote.ts';
	import { authMessages } from '#lib/auth-messages.ts';
	import { Button, Field, Input, Notice } from '#lib/ui/index.ts';

	let { onconfirmed, oncancel }: { onconfirmed: () => void; oncancel: () => void } = $props();

	/** Offer "Use a passkey" (the user has one). */
	const passkey = $derived((await getPasskeys()).length > 0);

	const confirm = new ConfirmIdentity(
		{ startPasskeyConfirm, finishPasskeyConfirm, sendConfirmCode, confirmWithCode },
		{ onconfirmed: () => onconfirmed(), messages: authMessages }
	);
</script>

<div class="grid gap-4">
	<p class="m-0 text-sm text-muted">
		For your safety, confirm it’s you first. You won’t be asked again for 10 minutes.
	</p>

	{#if confirm.sentOn}
		<form class="grid gap-4" onsubmit={confirm.submitCode}>
			<Field
				label="Code"
				id="confirm-code"
				help={confirm.sentOn === 'email'
					? 'We emailed you a 6-digit code.'
					: 'Materia can’t send email, so the code is in the server log.'}
			>
				<Input
					id="confirm-code"
					bind:value={confirm.code}
					autocomplete="one-time-code"
					inputmode="numeric"
					placeholder="123456"
					maxlength={7}
					mono
					class="tracking-widest"
					required
				/>
			</Field>
			{#if confirm.error}<Notice tone="err">{confirm.error}</Notice>{/if}
			<div class="flex justify-end gap-2">
				<Button variant="ghost" disabled={confirm.pending === 'send'} onclick={confirm.sendCode}>
					Send a new code
				</Button>
				<Button type="submit" variant="primary" disabled={confirm.pending === 'code'}>
					<ShieldCheck size={15} />Confirm
				</Button>
			</div>
		</form>
	{:else}
		<div class="grid gap-2">
			{#if passkey}
				<Button
					variant="primary"
					disabled={confirm.pending === 'passkey'}
					onclick={confirm.withPasskey}
				>
					<Fingerprint size={15} />Use a passkey
				</Button>
			{/if}
			<Button
				variant={passkey ? 'secondary' : 'primary'}
				disabled={confirm.pending === 'send'}
				onclick={confirm.sendCode}
			>
				<Mail size={15} />Email me a code
			</Button>
		</div>
		{#if confirm.error}<Notice tone="err">{confirm.error}</Notice>{/if}
		<div class="flex justify-end">
			<Button variant="ghost" onclick={oncancel}>Cancel</Button>
		</div>
	{/if}
</div>
