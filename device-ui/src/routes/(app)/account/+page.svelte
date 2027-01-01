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
		Panel,
		api,
		errorText,
		roleName,
		type LoginToken,
		SectionCard,
		SettingRow
	} from '#sdk/device-ui';
	import { logout } from '#device-ui/lib/auth.ts';
	import type { PageProps } from './$types';

	let { data }: PageProps = $props();

	const session = $derived(data.session);
	const accounts = $derived(data.device.kind === 'hub');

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

<div class="mx-auto grid w-full max-w-3xl gap-4">
	<!-- Who: avatar, name, role. Stacked and centred on phones. -->
	<Panel class="flex flex-col items-center gap-4 px-5 py-6 text-center sm:flex-row sm:text-left">
		<Avatar name={session.user} size="xl" solid class="ring-4 ring-accent-soft" />
		<div class="grid min-w-0 gap-1">
			<h1 class="truncate text-xl font-semibold tracking-tight">{session.user}</h1>
			<p class="text-sm text-muted">Logged in to {data.device.name}</p>
		</div>
		{#if accounts}
			<Badge tone="accent" class="sm:ml-auto">{roleName(session.caps) || 'User'}</Badge>
		{/if}
	</Panel>

	{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}

	<SectionCard title="Security" flush>
		{#if links}
			<SettingRow icon={Smartphone} title="Log in on another device">
				With a link that works once: scan it with your phone or open it there.
				{#snippet action()}
					<Button class="max-sm:h-11 max-sm:w-full" disabled={busy} onclick={createLink}>
						{link ? 'New link' : 'Create link'}
					</Button>
				{/snippet}
			</SettingRow>
			{#if link}
				<div class="border-t border-border p-4 sm:p-5"><LoginLink {link} /></div>
			{/if}
		{:else}
			<SettingRow icon={KeyRound} title="Password">
				{accounts
					? 'The admin’s password is set in the app under the hub’s settings.'
					: 'Set in the app under the device’s settings.'}
			</SettingRow>
		{/if}
	</SectionCard>

	{#if accounts}
		<SectionCard
			title="API tokens"
			description="For scripts and other systems: they may do what this account may, until you delete them. Logging out doesn’t end them."
			flush
		>
			<ApiTokens account={session.id} />
		</SectionCard>

		<SectionCard
			title="Access"
			description={session.caps.length
				? 'Besides the devices and scenes shared with you, this account may:'
				: 'This account uses the devices and scenes shared with it.'}
			flush
		>
			<ul class="divide-y divide-border">
				{#each CAPABILITIES as cap (cap)}
					{const has = $derived(session.caps.includes(cap))}
					<li>
						<SettingRow
							icon={has ? Check : Lock}
							tone={has ? 'ok' : 'neutral'}
							title={CAPABILITY_INFO[cap].label}
						>
							{CAPABILITY_INFO[cap].description}
							<span class="sr-only">{has ? 'Allowed' : 'Not allowed'}</span>
						</SettingRow>
					</li>
				{/each}
			</ul>
		</SectionCard>
	{/if}

	<Panel divided>
		<SettingRow
			icon={Smartphone}
			title="Log out other devices"
			disabled={busy}
			onclick={logoutOthers}
		>
			E.g. after losing a phone; this browser stays logged in
		</SettingRow>
		<SettingRow icon={LogOut} title="Log out" tone="err" onclick={logout}>
			On this browser
		</SettingRow>
	</Panel>
</div>
