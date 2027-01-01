<!--
  The user menu in the header: the account (`#/account`), the pages marked `menu` (the admin page) and logging out.
-->
<script lang="ts">
	import LogOut from '@lucide/svelte/icons/log-out';
	import UserRound from '@lucide/svelte/icons/user-round';
	import { page } from '$app/state';
	import { Avatar, MenuItem, Popover, roleName, type Session } from '#sdk/device-ui';
	import { logout } from './auth';

	let { session }: { session: Session } = $props();

	let open = $state(false);
	let anchor = $state<HTMLElement>();
	const pages = $derived(page.data.pages?.filter((p) => p.menu) ?? []);
	const current = $derived(page.data.current);
	const onAccount = $derived(page.route.id === '/(app)/account');
	const here = $derived(onAccount || !!current?.menu);
	const role = $derived(
		page.data.device.kind === 'hub' ? roleName(session.caps) || 'User' : 'Account'
	);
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
		<h2 class="truncate text-sm font-medium">{session.user}</h2>
		<span class="shrink-0 text-xs text-muted">{role}</span>
	</header>
	<div role="menu" tabindex="-1" class="grid gap-0.5 p-1">
		<MenuItem href="#/account" current={onAccount}>
			<UserRound size={16} class="shrink-0 {onAccount ? 'text-accent' : 'text-muted'}" />Account
		</MenuItem>
		{#each pages as p (p.id)}
			{const on = $derived(p.id === current?.id)}
			<MenuItem href="#{p.path}" current={on}>
				{#if p.icon}
					<p.icon size={16} class={['shrink-0', on ? 'text-accent' : 'text-muted']} />
				{/if}
				<span class="truncate">{p.title}</span>
			</MenuItem>
		{/each}
		<div class="my-0.5 border-t border-border"></div>
		<MenuItem onclick={logout}>
			<LogOut size={16} class="shrink-0 text-muted" />Log out
		</MenuItem>
	</div>
</Popover>
