<!--
  The user menu in the header: the account (`#/account`), the pages marked `menu` (the admin page) and logging out; a
  click on an item closes it.
-->
<script lang="ts">
	import LogOut from '@lucide/svelte/icons/log-out';
	import UserRound from '@lucide/svelte/icons/user-round';
	import { Avatar, MenuItem, Popover, roleName, session } from '#sdk/device-ui';
	import type { ShellPage } from './types';

	let {
		pages,
		current,
		onAccount,
		accounts,
		onlogout
	}: {
		/** The pages marked `menu`. */
		pages: ShellPage[];
		/** The page shown now. */
		current: ShellPage | undefined;
		/** The account page is shown now. */
		onAccount: boolean;
		/** A hub with accounts. */
		accounts: boolean;
		onlogout: () => void;
	} = $props();

	let open = $state(false);
	let anchor = $state<HTMLElement>();
	const here = $derived(onAccount || (!!current && pages.includes(current)));
	const role = $derived(accounts ? roleName(session.caps) || 'User' : 'Account');
</script>

<div class="flex" bind:this={anchor}>
	<button
		type="button"
		class={[
			'flex size-9 cursor-pointer items-center justify-center rounded-full',
			here ? 'bg-accent-soft' : open ? 'bg-surface-2' : 'hover:bg-surface-2'
		]}
		aria-haspopup="menu"
		aria-expanded={open}
		aria-label="Account: {session.user}"
		onclick={() => (open = !open)}
	>
		<Avatar name={session.user} size="sm" solid />
	</button>
</div>
<Popover bind:open {anchor} title={session.user} placement="bottom-end" class="w-56 p-0">
	<!-- Like a dialog's header; on phones the menu is a dialog with the name as its title. -->
	<header
		class="flex h-9 items-center justify-between gap-3 border-b border-border bg-surface-2/50 px-3 max-sm:hidden"
	>
		<h2 class="m-0 truncate text-sm font-medium">{session.user}</h2>
		<span class="shrink-0 text-xs text-muted">{role}</span>
	</header>
	<!-- Keys on an item click it too. -->
	<!-- svelte-ignore a11y_click_events_have_key_events -->
	<div
		role="menu"
		tabindex="-1"
		class="grid gap-0.5 p-1"
		onclick={(e) => (e.target as Element).closest('[role=menuitem]') && (open = false)}
	>
		<MenuItem href="#/account" current={onAccount}>
			<UserRound size={16} class="shrink-0 {onAccount ? 'text-accent' : 'text-muted'}" />Account
		</MenuItem>
		{#each pages as page (page.id)}
			{const on = $derived(page === current)}
			<MenuItem href="#{page.path}" current={on}>
				{#if page.icon}
					<page.icon size={16} class={['shrink-0', on ? 'text-accent' : 'text-muted']} />
				{/if}
				<span class="truncate">{page.title}</span>
			</MenuItem>
		{/each}
		<div class="my-0.5 border-t border-border"></div>
		<MenuItem onclick={onlogout}>
			<LogOut size={16} class="shrink-0 text-muted" />Log out
		</MenuItem>
	</div>
</Popover>
