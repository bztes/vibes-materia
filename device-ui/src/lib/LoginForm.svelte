<!--
  Logging in: hub accounts paste a one-time link (e.g. in a home screen app, which links don't open
  in; opened in the browser it goes to `#/login/<token>`), the built-in admin has a password.
-->
<script lang="ts">
	import { refreshAll } from '$app/navigation';
	import { page } from '$app/state';
	import { Button, Input, Panel, errorText, loginToken } from '#sdk/device-ui';
	import { login, redeem } from './auth';

	const accounts = $derived(page.data.device.kind === 'hub');

	let link = $state('');
	let linkError = $state('');
	let password = $state('');
	let passwordError = $state('');
	let busy = $state(false);

	/** Logs in, then shows the page this form is in the place of. Returns what went wrong. */
	async function run(action: () => Promise<void>): Promise<string> {
		busy = true;
		try {
			await action();
			await refreshAll();
			return '';
		} catch (err) {
			return errorText(err);
		} finally {
			busy = false;
		}
	}

	async function withLink(e: SubmitEvent) {
		e.preventDefault();
		const token = loginToken(link);
		linkError = token ? await run(() => redeem(token)) : 'That isn’t a login link.';
	}

	async function withPassword(e: SubmitEvent) {
		e.preventDefault();
		passwordError = await run(() => login(password));
	}
</script>

<Panel as="div" class="mx-auto mt-12 grid max-w-xs gap-5 p-6">
	{#if accounts}
		<form class="grid gap-3" onsubmit={withLink}>
			<h1 class="text-lg font-semibold">Log in</h1>
			<p class="text-sm text-muted">
				Open your login link in this browser or paste it here. You get one from an admin of the hub,
				or under “Account” where you’re logged in.
			</p>
			<Input
				autocomplete="off"
				autocapitalize="none"
				spellcheck={false}
				placeholder="Login link"
				aria-label="Login link"
				required
				class="h-10"
				bind:value={link}
			/>
			{#if linkError}<p class="text-sm text-err" role="alert">{linkError}</p>{/if}
			<Button variant="primary" type="submit" disabled={busy} class="h-10">Log in</Button>
		</form>
		<div class="flex items-center gap-3 text-xs text-muted">
			<span class="h-px flex-1 bg-border"></span>or<span class="h-px flex-1 bg-border"></span>
		</div>
	{/if}
	<form class="grid gap-3" onsubmit={withPassword}>
		{#if accounts}
			<h2 class="text-sm font-semibold">Log in as admin</h2>
		{:else}
			<h1 class="text-lg font-semibold">Log in</h1>
		{/if}
		<p class="text-sm text-muted">
			The password is set in the app under the {accounts ? 'hub' : 'device'}’s settings.
		</p>
		<input type="text" autocomplete="username" value="admin" hidden readonly />
		<Input
			type="password"
			autocomplete="current-password"
			placeholder="Admin password"
			aria-label="Admin password"
			required
			class="h-10"
			bind:value={password}
		/>
		{#if passwordError}<p class="text-sm text-err" role="alert">{passwordError}</p>{/if}
		<Button variant={accounts ? 'secondary' : 'primary'} type="submit" disabled={busy} class="h-10">
			Log in
		</Button>
	</form>
</Panel>
