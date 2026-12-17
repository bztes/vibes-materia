<!--
  Changing the own password (hub accounts). `known`: the current password when it is already known
  (just logged in with a generated one), so it isn't asked again. Saving gets a new token; the
  account's other sessions are logged out.
-->
<script lang="ts">
	import Eye from '@lucide/svelte/icons/eye';
	import EyeOff from '@lucide/svelte/icons/eye-off';
	import type { Snippet } from 'svelte';
	import { untrack } from 'svelte';
	import { Button, Input, api, errorText, setToken } from '#sdk/device-ui';

	let {
		user,
		known = '',
		onsaved,
		actions
	}: {
		user: string;
		known?: string;
		onsaved: () => void;
		/** Beside the save button, e.g. Cancel. */
		actions?: Snippet;
	} = $props();

	let current = $state(untrack(() => known));
	let askCurrent = $state(untrack(() => !known));
	let next = $state('');
	let confirm = $state('');
	let show = $state(false);
	let error = $state('');
	let busy = $state(false);

	const tooShort = $derived(next.length > 0 && next.length < 8);
	const mismatch = $derived(confirm.length > 0 && next !== confirm);

	async function save(e: SubmitEvent) {
		e.preventDefault();
		error = '';
		if (next.length < 8 || next.length > 64) error = 'The new password needs 8–64 characters.';
		else if (next !== confirm) error = 'The new passwords don’t match.';
		else if (next === current) error = 'Choose a password different from the current one.';
		if (error) return;
		busy = true;
		try {
			const res = await api<{ token: string }>('/api/v1/auth/password', {
				body: { current, password: next }
			});
			setToken(res.token);
			current = next = confirm = '';
			onsaved();
		} catch (err) {
			error = errorText(err);
			askCurrent = true; // let them check it
		} finally {
			busy = false;
		}
	}
</script>

<form class="grid gap-4" onsubmit={save}>
	<input type="text" autocomplete="username" value={user} hidden readonly />
	{#if askCurrent}
		<label class="grid gap-1.5">
			<span class="text-sm font-medium">Current password</span>
			<Input
				type={show ? 'text' : 'password'}
				autocomplete="current-password"
				required
				class="h-11 sm:h-10"
				bind:value={current}
			/>
		</label>
	{/if}
	<label class="grid gap-1.5">
		<span class="flex items-center justify-between gap-2 text-sm font-medium">
			New password
			<span class={['text-xs font-normal', tooShort ? 'text-err' : 'text-muted']}
				>8–64 characters</span
			>
		</span>
		<div class="relative">
			<Input
				type={show ? 'text' : 'password'}
				autocomplete="new-password"
				required
				minlength={8}
				maxlength={64}
				invalid={tooShort}
				class="h-11 pr-11 sm:h-10"
				bind:value={next}
			/>
			<button
				type="button"
				class="absolute inset-y-0 right-0 grid w-11 cursor-pointer place-items-center rounded-r-lg text-muted hover:text-fg"
				aria-label={show ? 'Hide passwords' : 'Show passwords'}
				aria-pressed={show}
				onclick={() => (show = !show)}
			>
				{#if show}<EyeOff size={16} />{:else}<Eye size={16} />{/if}
			</button>
		</div>
	</label>
	<label class="grid gap-1.5">
		<span class="text-sm font-medium">Repeat new password</span>
		<Input
			type={show ? 'text' : 'password'}
			autocomplete="new-password"
			required
			invalid={mismatch}
			class="h-11 sm:h-10"
			bind:value={confirm}
		/>
		{#if mismatch}<span class="text-xs text-err">Doesn’t match the new password.</span>{/if}
	</label>
	{#if error}<p class="m-0 text-sm text-err" role="alert">{error}</p>{/if}
	<div class="flex flex-col-reverse gap-2 sm:flex-row sm:justify-end">
		{@render actions?.()}
		<Button variant="primary" type="submit" disabled={busy} class="max-sm:h-11"
			>{busy ? 'Saving…' : 'Save password'}</Button
		>
	</div>
</form>
