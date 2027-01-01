<!--
  An opened login link (`#/login/<token>`). Asks first, so nothing uses it up by just loading the
  page (a messenger's preview, the admin trying it).
-->
<script lang="ts">
	import { goto } from '$app/navigation';
	import { Button, Notice, errorText, panel } from '#sdk/device-ui';
	import { redeem } from '#device-ui/lib/auth.ts';
	import type { PageProps } from './$types';

	let { data, params }: PageProps = $props();

	let error = $state('');
	let busy = $state(false);

	const home = () => goto('#/', { replace: true, refreshAll: true });

	async function submit(e: SubmitEvent) {
		e.preventDefault();
		busy = true;
		try {
			await redeem(params.token);
			await home();
		} catch (err) {
			error = errorText(err);
		} finally {
			busy = false;
		}
	}
</script>

<form class={panel({ class: 'mx-auto mt-12 grid max-w-xs gap-4 p-6' })} onsubmit={submit}>
	<div class="grid gap-1">
		<h1 class="text-lg font-semibold">Log in to {data.device.name}</h1>
		<p class="text-sm text-muted">
			This link works once and logs in this browser. Is it the one you normally use?
		</p>
	</div>
	{#if data.user}
		<Notice tone="warn">
			You’re logged in as {data.user}. The link logs you in as its account instead.
		</Notice>
	{/if}
	{#if error}
		<Notice tone="err">{error}</Notice>
		<p class="text-sm text-muted">Ask an admin of the hub for a new link.</p>
	{/if}
	<div class="grid gap-2">
		<Button variant="primary" type="submit" disabled={busy || !!error} class="h-11">
			{busy ? 'Logging in…' : 'Log in'}
		</Button>
		{#if data.user || error}
			<Button variant="ghost" class="h-11" onclick={home}>
				{data.user ? `Stay logged in as ${data.user}` : 'Back'}
			</Button>
		{/if}
	</div>
</form>
