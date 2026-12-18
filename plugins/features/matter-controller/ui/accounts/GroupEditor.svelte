<!--
  One group's page (admins): its name, capabilities and members, what is shared with
  it, and deleting it. Members get the group's capabilities and everything shared with it.
-->
<script lang="ts">
	import { Avatar, api, Badge, Checkbox, Input, Notice, roleName, withAdmin } from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';
	import { membersText, type Directory, type Group, type Item } from '../access';
	import CapabilityChecklist from './CapabilityChecklist.svelte';
	import DeleteRow from './DeleteRow.svelte';
	import FormActions from './FormActions.svelte';
	import SettingsSection from './SettingsSection.svelte';
	import SharedWith from './SharedWith.svelte';

	let {
		group,
		dir,
		resources,
		busy,
		error,
		run,
		onback
	}: {
		/** Missing: a new group. */
		group?: Group;
		dir: Directory;
		resources: { devices?: Item[]; scenes?: Item[]; automations?: Item[] };
		busy: boolean;
		error?: string;
		run: (action: () => Promise<unknown>, done: string) => void;
		onback: () => void;
	} = $props();

	// svelte-ignore state_referenced_locally
	let name = $state(group?.name ?? '');
	// svelte-ignore state_referenced_locally
	let caps = $state<Capability[]>([...(group?.caps ?? [])]);
	// svelte-ignore state_referenced_locally
	let members = $state<number[]>([...(group?.members ?? [])]);

	const people = $derived(dir.accounts.filter((a) => !a.builtin));

	function toggleMember(id: number, on: boolean) {
		members = on ? [...members, id] : members.filter((m) => m !== id);
	}

	function save(e: SubmitEvent) {
		e.preventDefault();
		const body = { name: name.trim(), caps, members };
		const g = group;
		run(
			() =>
				g
					? api(`/api/v1/auth/groups/${g.id}`, { method: 'PUT', body })
					: api('/api/v1/auth/groups', { body }),
			`${body.name} saved.`
		);
	}

	function remove() {
		const g = group;
		if (!g) return;
		run(() => api(`/api/v1/auth/groups/${g.id}`, { method: 'DELETE' }), `${g.name} deleted.`);
	}
</script>

<form class="grid gap-4" onsubmit={save}>
	<header class="flex items-center gap-3">
		<Avatar {name} size="lg" group />
		<div class="grid min-w-0 gap-1">
			<h2 class="m-0 truncate text-xl font-semibold tracking-tight">
				{group ? name || group.name : 'New group'}
			</h2>
			<div class="flex flex-wrap items-center gap-1.5">
				<Badge>{membersText(members.length)}</Badge>
				{#if caps.length}<Badge tone="accent">{roleName(caps)}</Badge>{/if}
			</div>
		</div>
	</header>

	<SettingsSection title="Name" hint="Shown when sharing, e.g. “Parents”, “Kids” or “Guests”.">
		<Input maxlength={23} required placeholder="Kids" class="h-11 sm:h-9" bind:value={name} />
	</SettingsSection>

	<SettingsSection
		title="Members"
		hint="They get what is shared with the group, and its capabilities."
		flush
	>
		{#if people.length}
			<ul class="m-0 grid list-none divide-y divide-border p-0">
				{#each people as a (a.id)}
					<li class="px-4 py-2.5 sm:px-5">
						<Checkbox
							checked={members.includes(a.id)}
							onchange={(e) => toggleMember(a.id, e.currentTarget.checked)}
						>
							<span class="flex items-center gap-2">
								<Avatar name={a.name} size="xs" />
								<span class="font-medium">{a.name}</span>
							</span>
						</Checkbox>
					</li>
				{/each}
			</ul>
		{:else}
			<p class="m-0 px-4 py-3 text-sm text-muted sm:px-5">No accounts yet.</p>
		{/if}
	</SettingsSection>

	<SettingsSection
		title="Capabilities"
		hint="What members may do besides using what is shared with them. None: they only use what is shared."
		flush
	>
		<CapabilityChecklist bind:caps admin={caps.includes('admin')} />
	</SettingsSection>

	{#if group}
		<SettingsSection title="Shared with {group.name}" hint="Directly or with everyone.">
			<SharedWith keys={[`g${group.id}`, '*']} caps={withAdmin(caps)} {dir} {...resources} />
		</SettingsSection>

		<section class="rounded-card border border-border bg-surface shadow-card">
			<DeleteRow title="Delete group" question="Delete {group.name}?" {busy} onconfirm={remove}>
				The accounts stay; they lose what was shared with {group.name} and its capabilities.
			</DeleteRow>
		</section>
	{/if}

	{#if error}<Notice tone="err">{error}</Notice>{/if}

	<FormActions {busy} save={group ? 'Save' : 'Create group'} {onback} />
</form>
