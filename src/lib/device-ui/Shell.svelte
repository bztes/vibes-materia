<!--
  The device web interface: login, pages (hash routing), the widget grid and the popup host. The header shows the page's
  title and the actions its widgets put there (`pageHeader`); the page list (those marked `menu`, the admin page, last) is a sidebar, below md a drawer behind the menu button; the user menu (own password, logging out) is at its foot, in the header without a page list. `#/` is the dashboard (the page with
  path `/`); a page whose widgets have several tabs has them as subpages (`#/admin/<tab>`), listed under it in the
  page list (beside it with the sidebar collapsed; above the widgets without a page list); a `?query` is for the page (`route.query`). Hub accounts
  change their own password here; with a generated one (new account, reset) they must first.
-->
<script lang="ts">
	import ChevronDown from '@lucide/svelte/icons/chevron-down';
	import ChevronUp from '@lucide/svelte/icons/chevron-up';
	import KeyRound from '@lucide/svelte/icons/key-round';
	import LogOut from '@lucide/svelte/icons/log-out';
	import Menu from '@lucide/svelte/icons/menu';
	import PanelLeftClose from '@lucide/svelte/icons/panel-left-close';
	import PanelLeftOpen from '@lucide/svelte/icons/panel-left-open';
	import X from '@lucide/svelte/icons/x';
	import { onMount, untrack } from 'svelte';
	import {
		ApiError,
		Button,
		Card,
		MenuItem,
		Notice,
		PopupHost,
		api,
		errorText,
		getToken,
		onUnauthorized,
		providePageHeader,
		route as hashRoute,
		session,
		setToken,
		Stored
	} from '#sdk/device-ui';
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
	/** Changing the own password: `forced` while the password is a generated one. */
	let changing = $state<'forced' | 'voluntary'>();
	let pw = $state({ current: '', next: '', confirm: '' });
	let pwError = $state('');
	let pwDone = $state(false);
	let pwBusy = $state(false);
	/** Just logged in with the generated password: it is the current one, no need to ask again. */
	let currentKnown = $state(false);

	/** Hubs have accounts: admins, and users who see only what they have grants for. */
	const accounts = $derived(device.kind === 'hub');
	const allowed = $derived(widgets.filter((w) => session.admin || w.access === 'account'));
	const shown = $derived(pages.filter((p) => allowed.some((w) => w.page === p.id)));
	const route = $derived(hashRoute.path);
	const onPage = (path: string) =>
		path === '/' ? route === '/' : route === path || route.startsWith(path + '/');
	/** The dashboard (`/`) is home; without one (a device, or no dashboard), the first page. */
	const home = $derived(shown.find((p) => p.path === '/') ?? shown[0]);
	const navPages = $derived(shown.filter((p) => !p.menu));
	const menuPages = $derived(shown.filter((p) => p.menu));
	const current = $derived(shown.find((p) => onPage(p.path)) ?? home);
	/** The page list (sidebar, drawer below md), once there are pages to tell apart. */
	const showNav = $derived(authed && !changing && shown.length > 1 && !!current);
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

	let menuOpen = $state(false);
	/** The page list's drawer below md. */
	let navOpen = $state(false);
	/** The sidebar from md on: thin (icons only) when collapsed; remembered per browser. */
	const sidebar = new Stored('espm.sidebar', 'open', (v) => v === 'open' || v === 'slim');
	const slim = $derived(sidebar.value === 'slim');

	/**
	 * The thin sidebar's subpage menu beside its page (fixed: the sidebar scrolls), moved up when it
	 * doesn't fit below; at most as high as the window, then it scrolls.
	 */
	function flyout(el: HTMLElement) {
		const page = el.parentElement!;
		const place = () => {
			el.style.display = '';
			const { top, right } = page.getBoundingClientRect();
			el.style.left = `${right}px`;
			// Its padding (py-2) keeps it off the window's edges.
			el.style.top = `${Math.max(0, Math.min(top - 8, innerHeight - el.offsetHeight))}px`;
		};
		// Following one of its links closes it (hover and focus would keep it open) until the pointer or focus comes back.
		const close = (e: MouseEvent) => {
			if (!(e.target as Element).closest('a')) return;
			el.style.display = 'none';
			(document.activeElement as HTMLElement | null)?.blur();
		};
		page.addEventListener('pointerenter', place);
		page.addEventListener('focusin', place);
		el.addEventListener('click', close);
		return () => {
			page.removeEventListener('pointerenter', place);
			page.removeEventListener('focusin', place);
			el.removeEventListener('click', close);
		};
	}

	interface Identity {
		user?: string;
		admin?: boolean;
		mustChange?: boolean;
	}
	/** Older firmware doesn't tell: then it's the admin. */
	function identify(who: Identity) {
		session.user = who.user ?? 'admin';
		session.admin = who.admin ?? true;
		changing = who.mustChange ? 'forced' : undefined;
	}
	/** The built-in admin's password is set in the app; accounts change theirs here. */
	const ownPassword = $derived(accounts && session.user !== 'admin');

	function startChange() {
		pw = { current: '', next: '', confirm: '' };
		pwError = '';
		pwDone = false;
		currentKnown = false;
		changing = 'voluntary';
	}

	async function changePassword(e: SubmitEvent) {
		e.preventDefault();
		pwError = '';
		if (pw.next.length < 8 || pw.next.length > 64)
			pwError = 'The new password needs 8–64 characters.';
		else if (pw.next !== pw.confirm) pwError = 'The new passwords don’t match.';
		else if (pw.next === pw.current) pwError = 'Choose a password different from the current one.';
		if (pwError) return;
		pwBusy = true;
		try {
			const res = await api<{ token: string }>('/api/v1/auth/password', {
				body: { current: pw.current, password: pw.next }
			});
			setToken(res.token);
			pw = { current: '', next: '', confirm: '' };
			changing = undefined;
			currentKnown = false;
			pwDone = true;
		} catch (err) {
			pwError = errorText(err);
			currentKnown = false; // let them check it
		} finally {
			pwBusy = false;
		}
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
			pw = { current: res.mustChange ? password : '', next: '', confirm: '' };
			currentKnown = !!res.mustChange;
			password = '';
			authed = true;
		} catch (err) {
			loginError = errorText(err);
		}
	}

	function closeMenuOutside(e: MouseEvent) {
		if (menuOpen && !(e.target as Element).closest('[data-user-menu]')) menuOpen = false;
	}

	function logout() {
		menuOpen = false;
		api('/api/v1/auth/logout', { method: 'POST' }).catch(() => {});
		setToken('');
		identify({});
		pwDone = false;
		authed = false;
	}
</script>

<!-- A page of the page list, with its subpages (tabs) below it; in the thin sidebar they open beside it. -->
{#snippet pageLink(page: ShellPage, thin: boolean)}
	{@const here = page === current}
	{@const subs = tabsOf(page)}
	{@const parent = subs.length > 1}
	{@const menuOnly = thin && parent}
	<div class="group relative">
		<!-- Thin with subpages: a button that only opens the menu beside it, it doesn't navigate. -->
		<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
		<svelte:element
			this={menuOnly ? 'button' : 'a'}
			type={menuOnly ? 'button' : undefined}
			href={menuOnly ? undefined : `#${page.path}`}
			aria-current={here && !parent ? 'page' : undefined}
			aria-label={thin ? page.title : undefined}
			title={thin && !parent ? page.title : undefined}
			class={[
				'flex w-full min-w-0 cursor-pointer items-center gap-2 rounded-md py-2 text-sm font-medium no-underline',
				thin ? 'justify-center' : 'px-2.5',
				here && (!parent || thin) ? 'bg-accent-soft text-accent' : 'text-fg hover:bg-surface-2'
			]}
		>
			{#if page.icon}
				<page.icon size={16} class={['shrink-0', here ? 'text-accent' : 'text-muted']} />
			{:else if thin}
				<span class="grid size-4 place-items-center text-xs font-semibold"
					>{page.title.slice(0, 1).toUpperCase()}</span
				>
			{/if}
			{#if !thin}<span class="truncate">{page.title}</span>{/if}
		</svelte:element>
		{#if parent && thin}
			<!-- A menu beside the sidebar, styled as the user menu (the padding keeps the hover). -->
			<div
				class="fixed z-30 hidden max-h-screen py-2 pl-3 group-focus-within:flex group-hover:flex"
				{@attach flyout}
			>
				<div
					class="grid min-h-0 w-56 gap-0.5 overflow-y-auto rounded-lg border border-border bg-surface p-1 shadow-card"
				>
					<div class="px-2.5 pt-1.5 pb-2 text-xs text-muted">{page.title}</div>
					{@render subLinks(page, subs, 'py-2')}
				</div>
			</div>
		{:else if parent}
			<div class="mt-0.5 ml-4.5 grid gap-0.5 border-l border-border pl-2">
				{@render subLinks(page, subs, 'py-1.5')}
			</div>
		{/if}
	</div>
{/snippet}

{#snippet subLinks(page: ShellPage, subs: string[], py: string)}
	{#each subs as t (t)}
		{@const on = page === current && t === tab}
		<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
		<a
			href="#{page.path}/{slug(t)}"
			aria-current={on ? 'page' : undefined}
			class={[
				'truncate rounded-md px-2.5 text-sm no-underline',
				py,
				on ? 'bg-accent-soft font-medium text-accent' : 'text-fg hover:bg-surface-2'
			]}>{t}</a
		>
	{/each}
{/snippet}

<!-- The user menu: in the header without a page list, else at the sidebar's foot (opening above it, beside it when thin). -->
{#snippet userMenu(place: 'header' | 'side' | 'thin')}
	<div class="relative" data-user-menu>
		<button
			type="button"
			class={[
				'flex cursor-pointer items-center gap-1.5 text-sm font-medium text-fg hover:bg-surface-2',
				place === 'header' && 'h-9 rounded-lg px-2.5',
				place === 'side' && 'w-full gap-2 rounded-md px-2.5 py-1.5',
				place === 'thin' && 'w-full justify-center rounded-md py-1.5'
			]}
			aria-haspopup="menu"
			aria-expanded={menuOpen}
			aria-label={place === 'thin' ? session.user : undefined}
			title={place === 'thin' ? session.user : undefined}
			onclick={() => (menuOpen = !menuOpen)}
		>
			<span
				class="grid size-6 shrink-0 place-items-center rounded-full bg-accent-soft text-xs font-semibold text-accent"
				>{session.user.slice(0, 1).toUpperCase()}</span
			>
			{#if place === 'header'}
				<span class="max-w-32 truncate max-sm:hidden">{session.user}</span>
				<ChevronDown size={14} class="text-muted" />
			{:else if place === 'side'}
				<span class="min-w-0 flex-1 truncate text-left">{session.user}</span>
				<ChevronUp size={14} class="shrink-0 text-muted" />
			{/if}
		</button>
		{#if menuOpen}
			<div
				role="menu"
				class={[
					'absolute z-30 grid w-56 gap-0.5 rounded-lg border border-border bg-surface p-1 shadow-card',
					place === 'header' && 'top-full right-0 mt-1',
					place === 'side' && 'bottom-full left-0 mb-1',
					place === 'thin' && 'bottom-0 left-full ml-3'
				]}
			>
				<div class="px-2.5 pt-1.5 pb-2 text-xs text-muted">
					Logged in as <strong class="text-fg">{session.user}</strong>
					{#if accounts}· {session.admin ? 'admin' : 'user'}{/if}
				</div>
				{#if !changing && ownPassword}
					<MenuItem onclick={() => ((menuOpen = false), (navOpen = false), startChange())}>
						<KeyRound size={16} class="text-muted" /> Change password
					</MenuItem>
				{/if}
				<MenuItem onclick={logout}>
					<LogOut size={16} class="text-muted" /> Log out
				</MenuItem>
			</div>
		{/if}
	</div>
{/snippet}

{#snippet pageList(thin = false)}
	<nav class="grid gap-0.5" aria-label="Pages">
		{#each navPages as page (page.id)}{@render pageLink(page, thin)}{/each}
		{#if navPages.length && menuPages.length}
			<div class="my-1 border-t border-border"></div>
		{/if}
		{#each menuPages as page (page.id)}{@render pageLink(page, thin)}{/each}
	</nav>
{/snippet}

<svelte:window
	onclick={closeMenuOutside}
	onkeydown={(e) => e.key === 'Escape' && (menuOpen = navOpen = false)}
/>

<!-- Header on top, below it the sidebar and the page, each scrolling on its own. -->
<div class="flex h-dvh flex-col bg-bg font-sans text-fg antialiased">
	<header class="shrink-0 border-b border-border bg-surface">
		<div class={['flex h-14 items-center gap-4 px-4', !showNav && 'mx-auto max-w-5xl']}>
			{#if showNav}
				<Button
					variant="ghost"
					size="icon"
					class="-mr-2 shrink-0 cursor-pointer md:hidden"
					aria-label="Pages"
					aria-expanded={navOpen}
					onclick={() => (navOpen = true)}
				>
					<Menu size={18} />
				</Button>
			{/if}
			<div class="flex min-w-0 items-center gap-2">
				<a href="#/" class="flex shrink-0 items-center gap-2 text-fg no-underline">
					<span
						class="grid size-7 place-items-center rounded-lg bg-accent text-sm font-bold text-accent-fg"
						>{name.slice(0, 1).toUpperCase()}</span
					>
					<span class={['font-semibold', showNav && 'max-sm:hidden']}>{name}</span>
				</a>
				{#if showNav}
					<h1 class="m-0 flex min-w-0 items-center gap-2 text-base font-semibold">
						<span class="text-muted max-sm:hidden" aria-hidden="true">/</span>
						{#if tabs.length > 1}
							<span class="shrink-0 font-normal text-muted max-sm:hidden">{current?.title}</span>
							<span class="text-muted max-sm:hidden" aria-hidden="true">/</span>
							<span class="truncate">{tab}</span>
						{:else}
							<span class="truncate">{current?.title}</span>
						{/if}
					</h1>
				{/if}
			</div>
			{#if authed && (pageHead.actions.length || !showNav)}
				<div class="ml-auto flex shrink-0 items-center gap-1">
					{#each pageHead.actions as action (action)}{@render action()}{/each}
					{#if !showNav}{@render userMenu('header')}{/if}
				</div>
			{/if}
		</div>
	</header>

	{#if showNav && navOpen}
		<div class="fixed inset-0 z-20 md:hidden">
			<button
				type="button"
				class="absolute inset-0 bg-fg/30"
				aria-label="Close pages"
				onclick={() => (navOpen = false)}
			></button>
			<div
				class="absolute inset-y-0 left-0 flex w-64 max-w-[85vw] flex-col gap-2 border-r border-border bg-surface p-2 shadow-card"
			>
				<div class="flex items-center justify-between pl-2.5">
					<span class="text-sm font-semibold">{name}</span>
					<Button
						variant="ghost"
						size="icon"
						class="cursor-pointer text-muted hover:text-fg"
						aria-label="Close pages"
						onclick={() => (navOpen = false)}
					>
						<X size={18} />
					</Button>
				</div>
				<!-- Following a link closes it. -->
				<!-- svelte-ignore a11y_click_events_have_key_events, a11y_no_static_element_interactions -->
				<div
					class="min-h-0 overflow-y-auto"
					onclick={(e) => (e.target as Element).closest('a') && (navOpen = false)}
				>
					{@render pageList()}
				</div>
				<div class="mt-auto border-t border-border pt-2">{@render userMenu('side')}</div>
			</div>
		</div>
	{/if}

	<div class="flex min-h-0 flex-1">
		{#if showNav}
			<aside
				class={[
					'hidden shrink-0 flex-col gap-2 border-r border-border bg-surface p-2 md:flex',
					slim ? 'w-14' : 'w-56'
				]}
			>
				<div class="min-h-0 flex-1 overflow-y-auto">{@render pageList(slim)}</div>
				<button
					type="button"
					class={[
						'flex cursor-pointer items-center gap-2 rounded-md py-2 text-sm text-muted hover:bg-surface-2 hover:text-fg',
						slim ? 'justify-center' : 'px-2.5'
					]}
					aria-label={slim ? 'Expand sidebar' : 'Collapse sidebar'}
					title={slim ? 'Expand sidebar' : undefined}
					onclick={() => (sidebar.value = slim ? 'open' : 'slim')}
				>
					{#if slim}<PanelLeftOpen size={16} />{:else}<PanelLeftClose size={16} />Collapse{/if}
				</button>
				<div class="border-t border-border pt-2">{@render userMenu(slim ? 'thin' : 'side')}</div>
			</aside>
		{/if}
		<main class="min-w-0 flex-1 overflow-y-auto">
			<div class={['px-4 py-6', showNav ? 'md:px-6' : 'mx-auto max-w-5xl']}>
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
				{:else if authed && changing}
					<form
						class="mx-auto mt-12 grid max-w-xs gap-3 rounded-card border border-border bg-surface p-6 shadow-card"
						onsubmit={changePassword}
					>
						<h1 class="m-0 text-lg font-semibold">
							{changing === 'forced' ? 'Choose your password' : 'Change password'}
						</h1>
						<p class="m-0 text-sm text-muted">
							{changing === 'forced'
								? `${session.user}, you logged in with a generated password. Set your own to continue.`
								: `For ${session.user}. Other sessions of this account are logged out.`}
						</p>
						<input type="text" autocomplete="username" value={session.user} hidden readonly />
						{#if !currentKnown}
							<input
								type="password"
								autocomplete="current-password"
								placeholder="Current password"
								required
								class="h-10 rounded-lg border border-border-strong bg-surface px-3"
								bind:value={pw.current}
							/>
						{/if}
						<input
							type="password"
							autocomplete="new-password"
							placeholder="New password (8–64 characters)"
							required
							minlength="8"
							maxlength="64"
							class="h-10 rounded-lg border border-border-strong bg-surface px-3"
							bind:value={pw.next}
						/>
						<input
							type="password"
							autocomplete="new-password"
							placeholder="Repeat new password"
							required
							class="h-10 rounded-lg border border-border-strong bg-surface px-3"
							bind:value={pw.confirm}
						/>
						{#if pwError}<p class="m-0 text-sm text-err">{pwError}</p>{/if}
						<Button variant="primary" type="submit" disabled={pwBusy}
							>{pwBusy ? 'Saving…' : 'Save password'}</Button
						>
						{#if changing === 'forced'}
							<Button variant="ghost" onclick={logout}>Log out</Button>
						{:else}
							<Button variant="ghost" onclick={() => (changing = undefined)}>Cancel</Button>
						{/if}
					</form>
				{:else if authed}
					{#if pwDone}
						<div class="mb-4"><Notice tone="ok">Your password is changed.</Notice></div>
					{/if}
					{#if tabs.length > 1 && !showNav}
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
									]}>{t}</a
								>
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
	<PopupHost />
</div>
