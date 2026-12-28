<!-- The code sent to a new email address, before it replaces the old one. -->
<script lang="ts">
	import type { Channel } from '@bztes/vibes-pwdless/client';
	import ShieldCheck from '@lucide/svelte/icons/shield-check';
	import { confirmNewEmail } from '#lib/remote/auth.remote.ts';
	import { Button, Field, Input } from '#lib/ui/index.ts';

	let {
		sentTo,
		channel,
		onconfirmed,
		oncancel
	}: {
		sentTo: string;
		channel: Channel;
		onconfirmed: () => void;
		oncancel: () => void;
	} = $props();

	// `for`: starts empty every time the dialog opens
	const form = $derived(confirmNewEmail.for(sentTo));
	const code = $derived(form.fields.code);
</script>

<form
	{...form.enhance(async ({ submit }) => {
		if (await submit()) onconfirmed();
	})}
	class="grid gap-4"
>
	<p class="m-0 text-sm text-muted">
		To make sure {sentTo} is yours, enter the code we sent there. Until then your email stays the same.
	</p>
	<Field
		label="Code"
		id="new-email-code"
		error={code.issues()?.[0]?.message}
		help={channel === 'log'
			? 'Materia can’t send email, so the code is in the server log.'
			: 'We emailed a 6-digit code to the new address.'}
	>
		<Input
			id="new-email-code"
			{...code.as('text')}
			autocomplete="one-time-code"
			inputmode="numeric"
			placeholder="123456"
			maxlength={7}
			mono
			class="tracking-widest"
			invalid={!!code.issues()}
			required
		/>
	</Field>
	<div class="flex justify-end gap-2">
		<Button type="button" variant="ghost" onclick={oncancel}>Cancel</Button>
		<Button type="submit" variant="primary" disabled={!!form.pending}>
			<ShieldCheck size={15} />Change email
		</Button>
	</div>
</form>
