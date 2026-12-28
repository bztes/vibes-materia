<!--
  The device web interface: login, pages (hash routing), the widget grid and the popup host. As on Apple's platforms,
  the pages are tabs: labels in the header's middle from md on, below it icons in a bar at the bottom (past five, the last
  is "More").
  The header has the hub's name (with the page's title where no tab shows it), the actions the page's widgets put there
  (`pageHeader`) and the user menu (`UserMenu`: the account, the pages marked `menu` such as the admin page, logging out).
  `#/` is the dashboard (the page with path `/`); a page whose widgets have several tabs has them as subpages
  (`#/admin/<tab>`), a segmented control above the widgets; a `?query` is for the page (`route.query`).
  `#/account` is the account page (`AccountPage`), opened from the user menu. Hub accounts logged in with a generated
  password (new account, reset) must first choose their own.
-->
<script lang="ts">
	import Ellipsis from '@lucide/svelte/icons/ellipsis';
	import { onMount, untrack } from 'svelte';
	import {
		ApiError,
		Button,
		Card,
		MenuItem,
		Notice,
		Popover,
		PopupHost,
		api,
		errorText,
		getToken,
		onUnauthorized,
		providePageHeader,
		route as hashRoute,
		can,
		session,
		setToken,
		CAPABILITIES
	} from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';
	import AccountPage from './AccountPage.svelte';
	import PasswordForm from './PasswordForm.svelte';
	import UserMenu from './UserMenu.svelte';
	import type { ShellPage, ShellProps } from './types';

	let { device, pages, widgets, preview = false }: ShellProps = $props();
	/** Actions of the page's widgets, e.g. the dashboard's "+". */
	const pageHead = providePageHeader();

	let authed = $state<boolean | undefined>(untrack(() => (preview ? true : undefined)));
	/** The session check couldn't reach the device (rebooting, Wi-Fi): retrying, still logged in. */
	let unreachable = $state(false);
	// The firmware's name until the device tells its own (one firmware, many devices).
	let name = $state(untrack(() => device.name));
	let user = $state('');
	let password = $state('');
	let loginError = $state('');
	/** Logged in with a generated password: choosing an own one comes first. */
	let mustChange = $state(false);
	/** That generated password, when just typed: no need to ask for it again. */
	let generated = $state('');

	/** Hubs have accounts: each sees the widgets of its capabilities, and the devices it has grants for. */
	const accounts = $derived(device.kind === 'hub');
	const allowed = $derived(widgets.filter((w) => can(w.access ?? 'admin')));
	const shown = $derived(pages.filter((p) => allowed.some((w) => w.page === p.id)));
	const listed = $derived(shown.filter((p) => !p.hidden));
	const route = $derived(hashRoute.path);
	const onPage = (path: string) =>
		path === '/' ? route === '/' : route === path || route.startsWith(path + '/');
	/** The dashboard (`/`) is home; without one (a device, or no dashboard), the first page. */
	const home = $derived(listed.find((p) => p.path === '/') ?? listed[0] ?? shown[0]);
	const navPages = $derived(listed.filter((p) => !p.menu));
	const menuPages = $derived(listed.filter((p) => p.menu));
	/** The account page isn't one of the pages: none of them is current there. */
	const onAccount = $derived(route === '/account');
	const current = $derived(onAccount ? undefined : (shown.find((p) => onPage(p.path)) ?? home));
	/** The tabs (pages), once there are pages to tell apart; those marked `menu` are in the user menu. */
	const showNav = $derived(authed && !mustChange && navPages.length > 1 && !!home);
	/** The header names the page after the hub's name, except on the dashboard. */
	const titled = $derived(showNav && (onAccount || current?.path !== '/'));
	/** A tab shows the page's title from md on: the header needn't. */
	const tabbed = $derived(!!current && navPages.includes(current));
	/** The bottom tab bar holds five: past that, four and "More" with the rest. */
	const barPages = $derived(navPages.length > 5 ? navPages.slice(0, 4) : navPages);
	const morePages = $derived(navPages.length > 5 ? navPages.slice(4) : []);
	let moreOpen = $state(false);
	let moreAnchor = $state<HTMLElement>();
	const onCurrent = $derived(allowed.filter((w) => w.page === current?.id));

	const slug = (tab: string) => tab.toLowerCase().replace(/[^a-z0-9]+/g, '-');
	const tabName = (w: (typeof allowed)[number]) => w.tab ?? 'General';
	/** Tabs (subpages) of each page in the order of their first widget. */
	const tabsByPage = $derived.by(() => {
		const map: Record<string, string[]> = {};
		for (const w of allowed) {
			const tabs = (map[w.page] ??= []);
			if (!tabs.includes(tabName(w))) tabs.push(tabName(w));
		}
		return map;
	});
	const tabsOf = (page: ShellPage) => tabsByPage[page.id] ?? [];
	const tabs = $derived(current ? tabsOf(current) : []);
	const tab = $derived.by(() => {
		const wanted = current && current.path !== '/' ? route.slice(current.path.length + 1) : '';
		return tabs.find((t) => slug(t) === wanted) ?? tabs[0];
	});
	const visible = $derived(onCurrent.filter((w) => tabName(w) === tab));

	interface Identity {
		user?: string;
		id?: number;
		admin?: boolean;
		caps?: Capability[];
		mustChange?: boolean;
	}
	/** Older firmware doesn't tell: then it's the admin; before capabilities, admins had all. */
	function identify(who: Identity) {
		session.user = who.user ?? 'admin';
		session.id = who.id ?? 0;
		session.admin = who.admin ?? true;
		session.caps = who.caps ?? (session.admin ? [...CAPABILITIES] : []);
		mustChange = !!who.mustChange;
	}

	onMount(() => {
		onUnauthorized(() => (authed = false));
		if (!preview) {
			fetch('/api/v1/info')
				.then((r) => r.json())
				.then((info: { name?: string }) => {
					if (info.name) document.title = name = info.name;
				})
				.catch(() => {});
			if (!getToken()) authed = false;
			else checkSession();
		}
		return () => clearTimeout(retry);
	});

	let retry: ReturnType<typeof setTimeout> | undefined;
	/** Only the device turning the token down logs out; not reaching it for a moment doesn't. */
	function checkSession() {
		api<Identity>('/api/v1/auth/me').then(
			(who) => {
				identify(who);
				authed = true;
			},
			(err) => {
				if (err instanceof ApiError && err.status < 500) authed = false;
				else {
					unreachable = true;
					retry = setTimeout(checkSession, 3000);
				}
			}
		);
	}

	async function login(e: SubmitEvent) {
		e.preventDefault();
		loginError = '';
		try {
			const body = accounts
				? { user: user.trim().toLowerCase() || 'admin', password }
				: { password };
			const res = await api<Identity & { token: string }>('/api/v1/auth/login', { body });
			setToken(res.token);
			identify(res);
			// A generated password is the current one: no need to type it again.
			generated = res.mustChange ? password : '';
			password = '';
			authed = true;
		} catch (err) {
			loginError = errorText(err);
		}
	}

	function logout() {
		api('/api/v1/auth/logout', { method: 'POST' }).catch(() => {});
		setToken('');
		identify({});
		generated = '';
		authed = false;
	}
</script>

{#snippet userMenu()}
	<UserMenu pages={menuPages} {current} {onAccount} {accounts} onlogout={logout} />
{/snippet}

<!-- A tab of the bottom bar: its icon (else its initial), the current one on a pill. -->
{#snippet barItem(page: ShellPage)}
	{const here = $derived(page === current)}
	<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
	<a
		href="#{page.path}"
		aria-current={here ? 'page' : undefined}
		aria-label={page.title}
		title={page.title}
		class={[
			'grid h-11 w-14 place-items-center rounded-full font-semibold no-underline transition-colors',
			here ? 'bg-accent-soft text-accent' : 'text-muted active:bg-surface-2'
		]}
	>
		{#if page.icon}
			<page.icon size={22} strokeWidth={here ? 2.25 : 1.75} />
		{:else}
			{page.title.slice(0, 1).toUpperCase()}
		{/if}
	</a>
{/snippet}

<!-- Header on top, below it the page scrolling on its own, on phones the tab bar at the bottom. -->
<div class="relative flex h-dvh flex-col bg-bg font-sans text-fg antialiased">
	<header class="shrink-0 border-b border-border bg-surface">
		<div class="mx-auto flex h-14 max-w-6xl items-center gap-4 px-4 md:px-6">
			<div class="flex min-w-0 flex-1 items-center gap-2">
				<a
					href="#/"
					class={['shrink-0 font-semibold text-fg no-underline', titled && 'max-md:hidden']}
				>
					{name}
				</a>
				{#if titled}
					<h1
						class={[
							'm-0 flex min-w-0 items-center gap-2 text-base font-semibold',
							tabbed && 'md:hidden'
						]}
					>
						<span class="text-muted max-md:hidden" aria-hidden="true">/</span>
						<span class="truncate">{onAccount ? 'Account' : current?.title}</span>
					</h1>
				{/if}
			</div>
			{#if showNav}
				<nav
					class="flex shrink-0 gap-0.5 rounded-full bg-surface-2 p-1 max-md:hidden"
					aria-label="Pages"
				>
					{#each navPages as page (page.id)}
						{const here = $derived(page === current)}
						<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
						<a
							href="#{page.path}"
							aria-current={here ? 'page' : undefined}
							class={[
								'rounded-full px-4 py-1.5 text-sm font-medium whitespace-nowrap no-underline',
								here ? 'bg-surface text-fg shadow-card' : 'text-muted hover:text-fg'
							]}
						>
							{page.title}
						</a>
					{/each}
				</nav>
			{/if}
			<div class="flex flex-1 items-center justify-end gap-1">
				{#if authed && pageHead.actions.length && !onAccount}
					{#each pageHead.actions as action (action)}{@render action()}{/each}
				{/if}
				{#if authed && !mustChange}{@render userMenu()}{/if}
			</div>
		</div>
	</header>

	<div class="flex min-h-0 flex-1">
		<main class="min-w-0 flex-1 overflow-y-auto">
			<!-- On phones the floating tab bar covers the foot: room to scroll past it. -->
			<div class={['mx-auto px-4 py-6', showNav ? 'max-w-6xl max-md:pb-28 md:px-6' : 'max-w-5xl']}>
				{#if authed === undefined && unreachable}
					<div class="mx-auto mt-12 max-w-xs">
						<Notice tone="warn">Can’t reach the device – trying again…</Notice>
					</div>
				{:else if authed === false}
					<form
						class="mx-auto mt-12 grid max-w-xs gap-3 rounded-card border border-border bg-surface p-6 shadow-card"
						onsubmit={login}
					>
						<h1 class="m-0 text-lg font-semibold">Log in</h1>
						<p class="m-0 text-sm text-muted">
							{accounts
								? 'Your account on this hub – or “admin” with the password shown in the app under the device’s settings.'
								: 'The password is shown in the app under the device’s settings.'}
						</p>
						{#if accounts}
							<input
								autocomplete="username"
								autocapitalize="none"
								placeholder="User (admin)"
								class="h-10 rounded-lg border border-border-strong bg-surface px-3"
								bind:value={user}
							/>
						{/if}
						<input
							type="password"
							autocomplete="current-password"
							placeholder="Password"
							class="h-10 rounded-lg border border-border-strong bg-surface px-3"
							bind:value={password}
						/>
						{#if loginError}<p class="m-0 text-sm text-err">{loginError}</p>{/if}
						<Button variant="primary" type="submit">Log in</Button>
					</form>
				{:else if authed && mustChange}
					<div
						class="mx-auto mt-6 grid max-w-sm gap-4 rounded-card border border-border bg-surface p-5 shadow-card sm:mt-12 sm:p-6"
					>
						<div class="grid gap-1">
							<h1 class="m-0 text-lg font-semibold">Choose your password</h1>
							<p class="m-0 text-sm text-muted">
								{session.user}, you logged in with a generated password. Set your own to continue.
							</p>
						</div>
						<PasswordForm
							user={session.user}
							known={generated}
							onsaved={() => ((mustChange = false), (generated = ''))}
						>
							{#snippet actions()}
								<Button variant="ghost" class="max-sm:h-11" onclick={logout}>Log out</Button>
							{/snippet}
						</PasswordForm>
					</div>
				{:else if authed && onAccount}
					<AccountPage {name} {accounts} onlogout={logout} />
				{:else if authed}
					{#if tabs.length > 1}
						<nav
							class="mb-5 flex w-fit max-w-full gap-0.5 overflow-x-auto rounded-lg border border-border bg-surface p-0.5"
							aria-label="{current?.title} sections"
						>
							{#each tabs as t (t)}
								<a
									href="#{current?.path}/{slug(t)}"
									aria-current={t === tab ? 'page' : undefined}
									class={[
										'rounded-md px-3 py-1.5 text-sm whitespace-nowrap no-underline',
										t === tab
											? 'bg-accent-soft font-medium text-accent'
											: 'text-muted hover:bg-surface-2 hover:text-fg'
									]}
								>
									{t}
								</a>
							{/each}
						</nav>
					{/if}
					<div class="grid gap-4 sm:grid-cols-2">
						{#each visible as widget, i (i)}
							{#if widget.plain}
								<div class="min-w-0 sm:col-span-2">
									<widget.component {...widget.props} />
								</div>
							{:else}
								<Card title={widget.title} wide={widget.wide}>
									<widget.component {...widget.props} />
								</Card>
							{/if}
						{:else}
							<p class="text-muted">Nothing here yet.</p>
						{/each}
					</div>
				{/if}
			</div>
		</main>
	</div>

	{#if showNav}
		<!-- A capsule floating above the page, translucent, as iOS's tab bar. -->
		<nav
			class="absolute inset-x-0 bottom-0 z-20 flex justify-center px-4 pb-[max(1rem,env(safe-area-inset-bottom))] md:hidden"
			aria-label="Pages"
		>
			<div
				class="flex max-w-full gap-1 rounded-full border border-border bg-surface/80 p-1 shadow-popover backdrop-blur-xl backdrop-saturate-150"
			>
				{#each barPages as page (page.id)}{@render barItem(page)}{/each}
				{#if morePages.length}
					{const here = $derived(!!current && morePages.includes(current))}
					<div class="flex" bind:this={moreAnchor}>
						<button
							type="button"
							class={[
								'grid h-11 w-14 cursor-pointer place-items-center rounded-full transition-colors',
								here ? 'bg-accent-soft text-accent' : 'text-muted active:bg-surface-2'
							]}
							aria-label="More"
							title="More"
							aria-haspopup="menu"
							aria-expanded={moreOpen}
							onclick={() => (moreOpen = !moreOpen)}
						>
							<Ellipsis size={22} strokeWidth={here ? 2.25 : 1.75} />
						</button>
					</div>
					<Popover bind:open={moreOpen} anchor={moreAnchor} title="More" class="w-56 p-1">
						<!-- svelte-ignore a11y_click_events_have_key_events -->
						<div
							role="menu"
							tabindex="-1"
							class="grid gap-0.5"
							onclick={(e) =>
								(e.target as Element).closest('[role=menuitem]') && (moreOpen = false)}
						>
							{#each morePages as page (page.id)}
								<MenuItem href="#{page.path}" current={page === current}>
									{#if page.icon}<page.icon size={16} class="shrink-0" />{/if}
									<span class="truncate">{page.title}</span>
								</MenuItem>
							{/each}
						</div>
					</Popover>
				{/if}
			</div>
		</nav>
	{/if}
	<PopupHost />
</div>
