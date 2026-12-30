<!--
  One account's page (admins): its login name (new ones), groups, own capabilities on top of its
  groups', what is shared with it, API tokens, login links, logging it out and deleting it.
-->
<script lang="ts">
	import Link from '@lucide/svelte/icons/link';
	import LogOut from '@lucide/svelte/icons/log-out';
	import UsersRound from '@lucide/svelte/icons/users-round';
	import {
		ApiTokens,
		api,
		Badge,
		Button,
		CAPABILITIES,
		Checkbox,
		Input,
		Notice,
		roleName,
		withAdmin,
		type LoginToken,
		Panel,
		SectionCard,
		SettingRow
	} from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';
	import type { Account, Directory, Item } from '../access';
	import CapabilityChecklist from './CapabilityChecklist.svelte';
	import DeleteRow from './DeleteRow.svelte';
	import EditorHeader from './EditorHeader.svelte';
	import FormActions from './FormActions.svelte';
	import SharedWith from './SharedWith.svelte';

	let {
		account,
		dir,
		resources,
		busy,
		error,
		run,
		groupHref,
		onback
	}: {
		/** Missing: a new account. */
		account?: Account;
		dir: Directory;
		resources: { devices?: Item[]; scenes?: Item[]; automations?: Item[] };
		busy: boolean;
		error?: string;
		run: (action: () => Promise<unknown>, done?: string) => void;
		groupHref: (id: number | 'new') => string;
		onback: () => void;
	} = $props();

	// The form starts from the account; polling doesn't reset it (the page is made anew per account).
	// svelte-ignore state_referenced_locally
	let name = $state(account?.name ?? '');
	// svelte-ignore state_referenced_locally
	let caps = $state<Capability[]>([...(account?.caps ?? [])]);
	// svelte-ignore state_referenced_locally
	let groups = $state<number[]>([...(account?.groups ?? [])]);

	const isNew = $derived(!account);
	const allGroups = $derived(dir.groups ?? []);
	/** The groups that give a capability. */
	const fromGroups = (cap: Capability) =>
		allGroups.filter((g) => groups.includes(g.id) && g.caps?.includes(cap)).map((g) => g.name);
	const effective = $derived(
		withAdmin(CAPABILITIES.filter((c) => caps.includes(c) || fromGroups(c).length))
	);
	/** Admin, own or from a group, gives every other capability. */
	const admin = $derived(effective.includes('admin'));

	function toggleGroup(id: number, on: boolean) {
		groups = on ? [...groups, id] : groups.filter((g) => g !== id);
	}

	function save(e: SubmitEvent) {
		e.preventDefault();
		const body = { caps, groups };
		const login = name.trim().toLowerCase();
		const a = account;
		run(
			() =>
				a
					? api(`/api/v1/auth/accounts/${a.id}`, { method: 'PUT', body })
					: api('/api/v1/auth/accounts', { body: { ...body, name: login } }),
			`${a?.name ?? login} saved.`
		);
	}

	function createLink() {
		const a = account;
		if (!a) return;
		run(async () => ({
			name: a.name,
			login: await api<LoginToken>('/api/v1/auth/links', { body: { account: a.id } })
		}));
	}

	function logOut() {
		const a = account;
		if (!a) return;
		run(
			() => api(`/api/v1/auth/accounts/${a.id}`, { method: 'PUT', body: { logout: true } }),
			`${a.name} is logged out everywhere.`
		);
	}

	function remove() {
		const a = account;
		if (!a) return;
		run(() => api(`/api/v1/auth/accounts/${a.id}`, { method: 'DELETE' }), `${a.name} deleted.`);
	}

	const keys = $derived(account ? [`u${account.id}`, ...groups.map((g) => `g${g}`), '*'] : []);
</script>

<form class="grid gap-4" onsubmit={save}>
	<EditorHeader {name} title={isNew ? 'New account' : name}>
		{#if effective.length}<Badge tone="accent">{roleName(effective)}</Badge>{/if}
		{#each allGroups.filter((g) => groups.includes(g.id)) as g (g.id)}
			<Badge tone="info"><UsersRound size={12} />{g.name}</Badge>
		{/each}
	</EditorHeader>

	{#if isNew}
		<SectionCard
			title="Login"
			description="No password: after saving, the hub shows a link that logs the account in."
		>
			<label class="grid gap-1.5">
				<span class="text-sm font-medium">Name</span>
				<Input
					autocomplete="off"
					autocapitalize="none"
					maxlength={23}
					pattern="[a-z0-9._\-]+"
					title="Lowercase letters, digits, . _ -"
					placeholder="anna"
					required
					class="h-11 sm:h-9"
					bind:value={name}
				/>
				<span class="text-xs text-muted">Lowercase letters, digits, . _ -</span>
			</label>
		</SectionCard>
	{/if}

	<SectionCard
		title="Groups"
		description="Members get what is shared with the group, and its capabilities."
		flush
	>
		{#if allGroups.length}
			<ul class="grid divide-y divide-border">
				{#each allGroups as g (g.id)}
					<li class="px-4 py-2.5 sm:px-5">
						<Checkbox
							checked={groups.includes(g.id)}
							onchange={(e) => toggleGroup(g.id, e.currentTarget.checked)}
						>
							<span class="grid">
								<span class="font-medium">{g.name}</span>
								<span class="text-xs text-muted">
									{g.caps?.length ? roleName(g.caps) : 'No capabilities'}
								</span>
							</span>
						</Checkbox>
					</li>
				{/each}
			</ul>
		{:else}
			<p class="px-4 py-3 text-sm text-muted sm:px-5">
				No groups yet.
				<!-- eslint-disable-next-line svelte/no-navigation-without-resolve -- a hash route of the device web interface -->
				<a href={groupHref('new')} class="font-medium text-accent">Make one</a> – e.g. “Parents” and “Kids”
				– to share with several accounts at once.
			</p>
		{/if}
	</SectionCard>

	<SectionCard
		title="Capabilities"
		description="What the account may do besides using what is shared with it – its groups’ and its own."
		flush
	>
		<CapabilityChecklist bind:caps {admin} via={fromGroups} />
	</SectionCard>

	{#if account}
		<SectionCard
			title="Shared with {account.name}"
			description="Directly, through a group or with everyone."
		>
			<SharedWith {keys} ownerId={account.id} caps={effective} {dir} {...resources} />
		</SectionCard>

		<SectionCard
			title="API tokens"
			description="For scripts and other systems: they may do what {account.name} may, until they are deleted."
			flush
		>
			<ApiTokens account={account.id} />
		</SectionCard>

		<Panel divided>
			<SettingRow icon={Link} title="Login link">
				Logs {account.name} in on one more browser. Replaces an earlier link not used yet.
				{#snippet action()}
					<Button disabled={busy} class="max-sm:w-full" onclick={createLink}>Create link</Button>
				{/snippet}
			</SettingRow>
			<SettingRow icon={LogOut} title="Log out everywhere">
				E.g. after losing a phone. {account.name} needs a new login link then. API tokens stay.
				{#snippet action()}
					<Button disabled={busy} class="max-sm:w-full" onclick={logOut}>Log out</Button>
				{/snippet}
			</SettingRow>
			<DeleteRow title="Delete account" question="Delete {account.name}?" {busy} onconfirm={remove}>
				{account.name} can’t log in anymore. What it owns stays; its automations stop until someone who
				manages them takes them over.
			</DeleteRow>
		</Panel>
	{/if}

	{#if error}<Notice tone="err">{error}</Notice>{/if}

	<FormActions {busy} save={isNew ? 'Create account' : 'Save'} {onback} />
</form>
