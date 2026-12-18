<!--
  The user menu in the header: the account (`#/account`), the pages marked `menu` (the admin page) and logging out; a
  click on an item closes it.
-->
<script lang="ts">
	import ChevronDown from '@lucide/svelte/icons/chevron-down';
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

<div class="flex min-w-0" bind:this={anchor}>
	<button
		type="button"
		class={[
			'flex h-9 min-w-0 cursor-pointer items-center gap-2 rounded-full pr-2 pl-1 text-sm font-medium text-fg max-sm:pr-1',
			here ? 'bg-accent-soft' : open ? 'bg-surface-2' : 'hover:bg-surface-2'
		]}
		aria-haspopup="menu"
		aria-expanded={open}
		aria-label="Account: {session.user}"
		onclick={() => (open = !open)}
	>
		<Avatar name={session.user} size="sm" solid />
		<span class="max-w-32 truncate max-sm:hidden">{session.user}</span>
		<ChevronDown size={14} class="shrink-0 text-muted max-sm:hidden" />
	</button>
</div>
<Popover bind:open {anchor} title="Account" placement="bottom-end" class="w-56 p-1">
	<!-- Keys on an item click it too. -->
	<!-- svelte-ignore a11y_click_events_have_key_events -->
	<div
		role="menu"
		tabindex="-1"
		class="grid gap-0.5"
		onclick={(e) => (e.target as Element).closest('[role=menuitem]') && (open = false)}
	>
		<div class="grid px-2.5 pt-1.5 pb-2 leading-tight">
			<span class="truncate text-sm font-medium">{session.user}</span>
			<span class="truncate text-xs text-muted">{role}</span>
		</div>
		<MenuItem href="#/account" current={onAccount}>
			<UserRound size={16} class="shrink-0 {onAccount ? 'text-accent' : 'text-muted'}" />Account
		</MenuItem>
		{#each pages as page (page.id)}
			{@const on = page === current}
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
