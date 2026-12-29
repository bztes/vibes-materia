<!--
  The account page (`#/account`): who is logged in, what the account may do (hubs), logging in on
  another device (hub accounts: with a login link; the built-in admin's password is set in the app), API tokens (hubs) and logging out.
-->
<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import KeyRound from '@lucide/svelte/icons/key-round';
	import Lock from '@lucide/svelte/icons/lock';
	import LogOut from '@lucide/svelte/icons/log-out';
	import Smartphone from '@lucide/svelte/icons/smartphone';
	import {
		ApiTokens,
		Avatar,
		Badge,
		Button,
		CAPABILITIES,
		CAPABILITY_INFO,
		LoginLink,
		Notice,
		api,
		errorText,
		roleName,
		session,
		type LoginToken
	} from '#sdk/device-ui';

	let {
		name,
		accounts,
		onlogout
	}: {
		/** The hub's or device's name. */
		name: string;
		/** A hub with accounts. */
		accounts: boolean;
		onlogout: () => void;
	} = $props();

	/** The built-in admin has a password instead, set in the app. */
	const links = $derived(accounts && session.id !== 0);
	let link = $state<LoginToken>();
	let busy = $state(false);
	let status = $state<{ tone: 'ok' | 'err'; text: string }>();

	async function run(action: () => Promise<void>) {
		busy = true;
		status = undefined;
		try {
			await action();
		} catch (err) {
			status = { tone: 'err', text: errorText(err) };
		} finally {
			busy = false;
		}
	}

	const createLink = () =>
		run(async () => {
			link = await api<LoginToken>('/api/v1/auth/links', { method: 'POST' });
		});

	const logoutOthers = () =>
		run(async () => {
			await api('/api/v1/auth/logout', { body: { others: true } });
			link = undefined; // ended too
			status = { tone: 'ok', text: 'Your other devices are logged out.' };
		});
</script>

{#snippet group(title: string, hint?: string)}
	<div class="px-1 pb-2">
		<h2 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">{title}</h2>
		{#if hint}<p class="m-0 mt-1 text-sm text-muted">{hint}</p>{/if}
	</div>
{/snippet}

{#snippet tile(Icon: typeof KeyRound, tone = 'bg-surface-2 text-muted')}
	<span class={['grid size-9 shrink-0 place-items-center rounded-lg', tone]}>
		<Icon size={18} />
	</span>
{/snippet}

<div class="mx-auto grid w-full max-w-2xl gap-7 sm:pt-2">
	<!-- Who: avatar, name, role. Stacked and centred on phones. -->
	<section
		class="flex flex-col items-center gap-4 rounded-card border border-border bg-surface px-5 py-6 text-center shadow-card sm:flex-row sm:text-left"
	>
		<Avatar name={session.user} size="xl" solid class="ring-4 ring-accent-soft" />
		<div class="grid min-w-0 gap-1">
			<h1 class="m-0 truncate text-xl font-semibold tracking-tight">{session.user}</h1>
			<p class="m-0 text-sm text-muted">Logged in to {name}</p>
		</div>
		{#if accounts}
			<Badge tone="accent" class="sm:ml-auto">{roleName(session.caps) || 'User'}</Badge>
		{/if}
	</section>

	{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}

	<section>
		{@render group('Security')}
		<div class="overflow-hidden rounded-card border border-border bg-surface shadow-card">
			{#if links}
				<div class="flex flex-wrap items-center gap-3 p-4 sm:px-5">
					{@render tile(Smartphone)}
					<span class="grid min-w-0 flex-1">
						<span class="text-sm font-medium">Log in on another device</span>
						<span class="text-sm text-muted">
							With a link that works once: scan it with your phone or open it there.
						</span>
					</span>
					<Button class="max-sm:h-11 max-sm:w-full" disabled={busy} onclick={createLink}>
						{link ? 'New link' : 'Create link'}
					</Button>
				</div>
				{#if link}
					<div class="border-t border-border p-4 sm:p-5"><LoginLink {link} /></div>
				{/if}
			{:else}
				<div class="flex items-center gap-3 p-4 sm:px-5">
					{@render tile(KeyRound)}
					<span class="grid min-w-0 flex-1">
						<span class="text-sm font-medium">Password</span>
						<span class="text-sm text-muted">
							{accounts
								? 'The admin’s password is set in the app under the hub’s settings.'
								: 'Set in the app under the device’s settings.'}
						</span>
					</span>
				</div>
			{/if}
		</div>
	</section>

	{#if accounts}
		<section>
			{@render group(
				'API tokens',
				'For scripts and other systems: they may do what this account may, until you delete them. Logging out doesn’t end them.'
			)}
			<div class="overflow-hidden rounded-card border border-border bg-surface shadow-card">
				<ApiTokens account={session.id} />
			</div>
		</section>

		<section>
			{@render group(
				'Access',
				session.caps.length
					? 'Besides the devices and scenes shared with you, this account may:'
					: 'This account uses the devices and scenes shared with it.'
			)}
			<ul
				class="m-0 list-none divide-y divide-border overflow-hidden rounded-card border border-border bg-surface p-0 shadow-card"
			>
				{#each CAPABILITIES as cap (cap)}
					{const has = $derived(session.caps.includes(cap))}
					<li class="flex items-start gap-3 p-4 sm:px-5">
						{@render tile(
							has ? Check : Lock,
							has ? 'bg-ok-soft text-ok' : 'bg-surface-2 text-muted'
						)}
						<span class="grid min-w-0 flex-1 gap-0.5">
							<span class={['text-sm font-medium', !has && 'text-muted']}>
								{CAPABILITY_INFO[cap].label}
							</span>
							<span class="text-sm text-muted">{CAPABILITY_INFO[cap].description}</span>
						</span>
						<span class="sr-only">{has ? 'Allowed' : 'Not allowed'}</span>
					</li>
				{/each}
			</ul>
		</section>
	{/if}

	<section>
		{@render group('Session')}
		<div
			class="divide-y divide-border overflow-hidden rounded-card border border-border bg-surface shadow-card"
		>
			<button
				type="button"
				class="flex w-full cursor-pointer items-center gap-3 p-4 text-left hover:bg-surface-2 sm:px-5"
				disabled={busy}
				onclick={logoutOthers}
			>
				{@render tile(Smartphone)}
				<span class="grid min-w-0 flex-1">
					<span class="text-sm font-medium">Log out other devices</span>
					<span class="text-sm text-muted">
						E.g. after losing a phone; this browser stays logged in
					</span>
				</span>
			</button>
			<button
				type="button"
				class="flex w-full cursor-pointer items-center gap-3 p-4 text-left hover:bg-err-soft sm:px-5"
				onclick={onlogout}
			>
				{@render tile(LogOut, 'bg-err-soft text-err')}
				<span class="grid min-w-0 flex-1">
					<span class="text-sm font-medium text-err">Log out</span>
					<span class="text-sm text-muted">On this browser</span>
				</span>
			</button>
		</div>
	</section>
</div>
