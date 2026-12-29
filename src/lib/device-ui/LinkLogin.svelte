<!--
  Logging in with a one-time link. `token`: the link that was opened – a card that asks first, so
  nothing uses it up by just loading the page (a messenger's preview, the admin trying it).
  Without: a field to paste a link into, e.g. in a home screen app, which links don't open in.
-->
<script lang="ts">
	import { Button, Input, Notice, errorText, loginToken } from '#sdk/device-ui';

	let {
		name,
		token,
		user,
		login
	}: {
		/** The hub's name. */
		name: string;
		token?: string;
		/** Who is logged in already. */
		user?: string;
		login: (token: string) => Promise<void>;
	} = $props();

	let pasted = $state('');
	let error = $state('');
	let busy = $state(false);

	async function submit(e: SubmitEvent) {
		e.preventDefault();
		error = '';
		const use = token ?? loginToken(pasted);
		if (!use) {
			error = 'That isn’t a login link.';
			return;
		}
		busy = true;
		try {
			await login(use);
		} catch (err) {
			error = errorText(err);
		} finally {
			busy = false;
		}
	}
</script>

{#if token}
	<form
		class="mx-auto mt-12 grid max-w-xs gap-4 rounded-card border border-border bg-surface p-6 shadow-card"
		onsubmit={submit}
	>
		<div class="grid gap-1">
			<h1 class="m-0 text-lg font-semibold">Log in to {name}</h1>
			<p class="m-0 text-sm text-muted">
				This link works once and logs in this browser. Is it the one you normally use?
			</p>
		</div>
		{#if user}
			<Notice tone="warn">
				You’re logged in as {user}. The link logs you in as its account instead.
			</Notice>
		{/if}
		{#if error}
			<Notice tone="err">{error}</Notice>
			<p class="m-0 text-sm text-muted">Ask an admin of the hub for a new link.</p>
		{/if}
		<div class="grid gap-2">
			<Button variant="primary" type="submit" disabled={busy || !!error} class="h-11">
				{busy ? 'Logging in…' : 'Log in'}
			</Button>
			{#if user || error}
				<Button variant="ghost" class="h-11" onclick={() => location.replace('#/')}>
					{user ? `Stay logged in as ${user}` : 'Back'}
				</Button>
			{/if}
		</div>
	</form>
{:else}
	<form class="grid gap-3" onsubmit={submit}>
		<h1 class="m-0 text-lg font-semibold">Log in</h1>
		<p class="m-0 text-sm text-muted">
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
			bind:value={pasted}
		/>
		{#if error}<p class="m-0 text-sm text-err" role="alert">{error}</p>{/if}
		<Button variant="primary" type="submit" disabled={busy} class="h-10">Log in</Button>
	</form>
{/if}
