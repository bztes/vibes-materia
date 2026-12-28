<!--
  The account page (`#/account`): who is logged in, what the account may do (hubs), its password
  (hub accounts change theirs here; the built-in admin's is set in the app) and logging out.
-->
<script lang="ts">
	import Check from '@lucide/svelte/icons/check';
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import KeyRound from '@lucide/svelte/icons/key-round';
	import Lock from '@lucide/svelte/icons/lock';
	import LogOut from '@lucide/svelte/icons/log-out';
	import Smartphone from '@lucide/svelte/icons/smartphone';
	import {
		Avatar,
		Badge,
		Button,
		CAPABILITIES,
		CAPABILITY_INFO,
		Notice,
		roleName,
		session
	} from '#sdk/device-ui';
	import PasswordForm from './PasswordForm.svelte';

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

	/** The built-in admin's password is set in the app; accounts change theirs here. */
	const ownPassword = $derived(accounts && session.user !== 'admin');
	let editing = $state(false);
	let saved = $state(false);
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

	{#if saved}
		<Notice tone="ok">Your password is changed. Your other sessions were logged out.</Notice>
	{/if}

	<section>
		{@render group('Security')}
		<div class="overflow-hidden rounded-card border border-border bg-surface shadow-card">
			{#if ownPassword}
				{#if editing}
					<div class="p-4 sm:p-5">
						<div class="mb-4 flex items-center gap-3">
							{@render tile(KeyRound, 'bg-accent-soft text-accent')}
							<div class="min-w-0">
								<div class="text-sm font-medium">Change password</div>
								<div class="text-sm text-muted">Other sessions of this account are logged out.</div>
							</div>
						</div>
						<PasswordForm user={session.user} onsaved={() => ((editing = false), (saved = true))}>
							{#snippet actions()}
								<Button variant="ghost" class="max-sm:h-11" onclick={() => (editing = false)}>
									Cancel
								</Button>
							{/snippet}
						</PasswordForm>
					</div>
				{:else}
					<button
						type="button"
						class="flex w-full cursor-pointer items-center gap-3 p-4 text-left hover:bg-surface-2 sm:px-5"
						onclick={() => ((editing = true), (saved = false))}
					>
						{@render tile(KeyRound)}
						<span class="grid min-w-0 flex-1">
							<span class="text-sm font-medium">Password</span>
							<span class="truncate text-sm tracking-widest text-muted">••••••••</span>
						</span>
						<span class="text-sm font-medium text-accent max-sm:hidden">Change</span>
						<ChevronRight size={18} class="shrink-0 text-muted sm:hidden" />
					</button>
				{/if}
			{:else}
				<div class="flex items-center gap-3 p-4 sm:px-5">
					{@render tile(Smartphone)}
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
		<div class="overflow-hidden rounded-card border border-border bg-surface shadow-card">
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
