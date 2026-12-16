<!-- After a sign-in link went out: where to find it. -->
<script lang="ts">
	import MailCheck from '@lucide/svelte/icons/mail-check';
	import type { Channel } from '@bztes/vibes-pwdless/client';
	import { Button } from '#lib/ui/index.ts';

	let { via, onback }: { via: Channel; onback: () => void } = $props();
</script>

<div class="grid justify-items-center gap-3 text-center">
	<MailCheck size={32} class="text-ok" />
	<h1 class="m-0 text-lg font-semibold">Check your inbox</h1>
	<p class="m-0 text-sm text-muted">
		{#if via === 'email'}
			If the account exists, a sign-in link is on its way. It works once and expires in 15 minutes.
		{:else}
			Materia can’t send email (no mail server under Admin → Settings). If the account exists, the
			sign-in link is in the server log: <code class="text-xs">docker compose logs materia</code>.
		{/if}
	</p>
	<Button variant="ghost" size="sm" onclick={onback}>Back</Button>
</div>
