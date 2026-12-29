<!--
  Accounts and groups of the hub's web interface (admins). Accounts belong to groups –
  e.g. Parents, Kids, Guests – and have capabilities (`CAPABILITIES`), their groups' and their own.
  Devices, scenes and automations are shared with accounts, groups or everyone on the thing itself
  (SharePanel); the pages here show what each gets (SharedWith). Nobody gives more than they have,
  nor edits an account or group that may do more (the hub checks too). Accounts have no passwords:
  the hub makes login links that work once, for the admin to pass on.
  A plain widget: the lists, or one account's or group's page (`?account=<id>|new`, `?group=<id>|new`).
-->
<script lang="ts">
	import ChevronLeft from '@lucide/svelte/icons/chevron-left';
	import ChevronRight from '@lucide/svelte/icons/chevron-right';
	import Plus from '@lucide/svelte/icons/plus';
	import {
		Avatar,
		Badge,
		Button,
		errorText,
		LoginLink,
		Notice,
		Poll,
		roleName,
		route,
		Spinner,
		type LoginToken
	} from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';
	import { untrack } from 'svelte';
	import { groupNames, type Account } from '../access';
	import AccountEditor from './AccountEditor.svelte';
	import type { Rule, Scene } from '../automations';
	import { directory, refresh as refreshDirectory } from '../sharing/directory.svelte';
	import GroupEditor from './GroupEditor.svelte';
	import type { Node } from '../matter';
	import SettingsSection from './SettingsSection.svelte';

	let {
		automations: withAutomations = false
	}: {
		/** The hub has scenes and automations to show what is shared. */
		automations?: boolean;
	} = $props();

	// The directory the sharing dialogs use too; kept fresh while the page is open.
	const dir = directory();
	$effect(() => {
		void refreshDirectory();
		const timer = setInterval(() => {
			if (document.visibilityState === 'visible') void refreshDirectory();
		}, 60000);
		return () => clearInterval(timer);
	});
	const nodes = new Poll<{ nodes: Node[] }>('/api/v1/controller/nodes', 60000);
	const scenes = untrack(() => withAutomations)
		? new Poll<{ scenes: Scene[] }>('/api/v1/controller/scenes', 60000)
		: undefined;
	const rules = untrack(() => withAutomations)
		? new Poll<{ rules: Rule[] }>('/api/v1/controller/automations', 60000)
		: undefined;

	const resources = $derived({
		devices: nodes.current?.nodes,
		scenes: scenes?.current?.scenes,
		automations: rules?.current?.rules.map((r) => ({ ...r, name: r.name || `Automation ${r.id}` }))
	});

	let busy = $state(false);
	let status = $state<{ tone: 'ok' | 'err'; text: string }>();
	/** A failed save, shown on the page it happened on. */
	let failed = $state<{ page?: string; text: string }>();
	/** A login link to pass on. */
	let login = $state<{ name: string; link: LoginToken }>();

	const listHref = $derived(`#${route.path}`);
	const accountHref = (id: number | 'new') => `#${route.path}?account=${id}`;
	const groupHref = (id: number | 'new') => `#${route.path}?group=${id}`;
	const back = () => (location.hash = listHref);

	const accountParam = $derived(route.query.get('account') ?? undefined);
	const groupParam = $derived(route.query.get('group') ?? undefined);
	const accounts = $derived(dir.current?.accounts ?? []);
	const groups = $derived(dir.current?.groups ?? []);

	/** Older firmware: only `admin`. */
	const capsOf = (a: Account): Capability[] => a.allCaps ?? a.caps ?? [];
	/** Admins manage every account but the built-in one (its password is set in the app). */
	const editable = (a: Account) => !a.builtin;

	const account = $derived(
		accountParam && accountParam !== 'new'
			? accounts.find((a) => String(a.id) === accountParam && editable(a))
			: undefined
	);
	const group = $derived(
		groupParam && groupParam !== 'new' ? groups.find((g) => String(g.id) === groupParam) : undefined
	);
	/** The page shown: made anew per account or group, so the form starts from it. */
	const page = $derived(
		accountParam !== undefined
			? `account:${accountParam}`
			: groupParam !== undefined
				? `group:${groupParam}`
				: undefined
	);

	const error = $derived(failed && failed.page === page ? failed.text : undefined);

	/** Done: back to the list, which shows how it went (or the login link). */
	async function run(action: () => Promise<unknown>, done?: string) {
		busy = true;
		failed = undefined;
		status = undefined;
		login = undefined;
		try {
			const res = (await action()) as Pick<Account, 'name' | 'login'> | undefined;
			if (res?.login) login = { name: res.name, link: res.login };
			else if (done) status = { tone: 'ok', text: done };
			back();
			await refreshDirectory();
		} catch (e) {
			failed = { page, text: errorText(e) };
		} finally {
			busy = false;
		}
	}

	/** A new page starts at its top. */
	const toTop = (el: HTMLElement) => el.scrollIntoView({ block: 'start' });
</script>

{#snippet newLink(href: string, label: string)}
	<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
	<a
		{href}
		class="inline-flex h-8 items-center gap-1.5 rounded-lg bg-accent px-2.5 text-xs font-medium text-accent-fg no-underline hover:bg-accent/90"
	>
		<Plus size={14} />
		{label}
	</a>
	<!-- eslint-enable svelte/no-navigation-without-resolve -->
{/snippet}

{#if page}
	<div class="mx-auto grid w-full max-w-3xl scroll-mt-6 gap-4" {@attach toTop}>
		<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
		<a
			href={listHref}
			class="-ml-1 flex w-fit items-center gap-1 rounded text-sm font-medium text-muted no-underline hover:text-fg"
		>
			<ChevronLeft size={16} /> Accounts
		</a>
		<!-- eslint-enable svelte/no-navigation-without-resolve -->

		{#if !dir.current}
			{#if dir.error}<p class="text-sm text-err">{dir.error}</p>{:else}<div
					class="flex justify-center py-10"
				>
					<Spinner />
				</div>{/if}
		{:else if accountParam !== undefined && (accountParam === 'new' || account)}
			{#key page}
				<AccountEditor
					{account}
					dir={dir.current}
					{resources}
					{busy}
					{error}
					{run}
					{groupHref}
					onback={back}
				/>
			{/key}
		{:else if groupParam !== undefined && (groupParam === 'new' || group)}
			{#key page}
				<GroupEditor {group} dir={dir.current} {resources} {busy} {error} {run} onback={back} />
			{/key}
		{:else}
			<Notice tone="warn">This doesn’t exist or you may not edit it.</Notice>
		{/if}
	</div>
{:else}
	<div class="mx-auto grid w-full max-w-3xl gap-4">
		{#if login}
			<SettingsSection
				title="Login link for {login.name}"
				hint="Let {login.name} scan it or open it in the browser they use."
			>
				<div class="grid gap-3">
					<LoginLink link={login.link} />
					<Button class="justify-self-end max-sm:w-full" onclick={() => (login = undefined)}>
						Done
					</Button>
				</div>
			</SettingsSection>
		{:else if status}
			<Notice tone={status.tone}>{status.text}</Notice>
		{/if}

		{#snippet groupActions()}{@render newLink(groupHref('new'), 'New group')}{/snippet}
		<SettingsSection
			title="Groups"
			hint="Share with a group once and every member gets it."
			actions={groupActions}
			flush
		>
			{#if dir.current}
				{#if groups.length}
					<ul class="m-0 list-none divide-y divide-border p-0">
						{#each groups as g (g.id)}
							{const count = $derived(g.members?.length ?? 0)}
							<li>
								<!-- eslint-disable svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
								<a
									href={groupHref(g.id)}
									class="flex items-center gap-3 px-4 py-3 text-fg no-underline hover:bg-surface-2 sm:px-5"
								>
									<!-- eslint-enable svelte/no-navigation-without-resolve -->
									<Avatar name={g.name} group />
									<span class="grid min-w-0 flex-1 gap-0.5">
										<span class="flex min-w-0 flex-wrap items-center gap-x-2 gap-y-1">
											<span class="truncate text-sm font-medium">{g.name}</span>
											{#if g.caps?.length}<Badge tone="accent">{roleName(g.caps)}</Badge>{/if}
										</span>
										<span class="truncate text-xs text-muted">
											{count
												? accounts
														.filter((a) => g.members?.includes(a.id))
														.map((a) => a.name)
														.join(', ')
												: 'No members'}
										</span>
									</span>
									<ChevronRight size={18} class="shrink-0 text-muted" />
								</a>
							</li>
						{/each}
					</ul>
				{:else}
					<p class="m-0 px-4 py-4 text-sm text-muted sm:px-5">
						No groups yet – e.g. “Parents” who may add devices and “Kids” who use what is shared
						with them.
					</p>
				{/if}
			{:else if dir.error}
				<p class="m-0 p-4 text-sm text-err">{dir.error}</p>
			{:else}
				<div class="flex justify-center py-8"><Spinner /></div>
			{/if}
		</SettingsSection>

		{#snippet accountActions()}{@render newLink(accountHref('new'), 'New account')}{/snippet}
		<SettingsSection title="Accounts" actions={accountActions} flush>
			{#if dir.current}
				<ul class="m-0 list-none divide-y divide-border p-0">
					{#each accounts as a (a.id)}
						{const open = $derived(editable(a))}
						{const caps = $derived(capsOf(a))}
						<li>
							<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
							<svelte:element
								this={open ? 'a' : 'div'}
								href={open ? accountHref(a.id) : undefined}
								class={[
									'flex items-center gap-3 px-4 py-3 text-fg no-underline sm:px-5',
									open && 'hover:bg-surface-2'
								]}
							>
								<Avatar name={a.name} />
								<span class="grid min-w-0 flex-1 gap-0.5">
									<span class="flex min-w-0 flex-wrap items-center gap-x-2 gap-y-1">
										<span class="truncate text-sm font-medium">{a.name}</span>
										{#if caps.length}<Badge tone="accent">{roleName(caps)}</Badge>{/if}
									</span>
									<span class="truncate text-xs text-muted">
										{a.builtin
											? 'Password set in the app · full access to everything'
											: groupNames(a, dir.current).join(', ') || 'No group'}
									</span>
								</span>
								{#if open}<ChevronRight size={18} class="shrink-0 text-muted" />{/if}
							</svelte:element>
						</li>
					{/each}
				</ul>
			{:else if dir.error}
				<p class="m-0 p-4 text-sm text-err">{dir.error}</p>
			{:else}
				<div class="flex justify-center py-8"><Spinner /></div>
			{/if}
		</SettingsSection>
	</div>
{/if}
