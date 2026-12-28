<!--
  Who something is shared with, and how much: accounts and groups each at a level, and everyone on
  the hub. Edits `share` in place; saving is the caller's. For an endpoint of a device (`override`),
  "No access" takes away what the device's share gives.
-->
<script lang="ts">
	import Globe from '@lucide/svelte/icons/globe';
	import X from '@lucide/svelte/icons/x';
	import { Avatar, Button, Select } from '#sdk/device-ui';
	import {
		groupNames,
		LEVEL_INFO,
		membersText,
		NONE,
		principalOf,
		principals,
		RUN,
		SHARE_LEVELS,
		type Directory,
		type Principal,
		type ResourceKind,
		type Share
	} from '../access';

	let {
		share = $bindable(),
		dir,
		kind,
		owner,
		override = false,
		compact = false
	}: {
		share: Share;
		dir: Directory | undefined;
		kind: ResourceKind;
		/** The owner's account id: has full access anyway, so not offered. */
		owner?: number;
		/** An endpoint's own shares: "No access" is a level too. */
		override?: boolean;
		compact?: boolean;
	} = $props();

	const levels = $derived([
		...SHARE_LEVELS.map((l) => ({
			value: String(l),
			label: LEVEL_INFO[kind][l].label,
			description: LEVEL_INFO[kind][l].description
		})),
		...(override
			? [
					{
						value: String(NONE),
						label: 'No access',
						description: 'Not this one, whatever the device’s sharing says'
					}
				]
			: [])
	]);
	const levelGroups = $derived([{ label: '', options: levels }]);
	const everyoneGroups = $derived([
		{
			label: '',
			options: [
				{
					value: '',
					label: override ? 'As the device' : 'No access',
					description: override ? 'What the device’s sharing gives' : 'Nobody else sees it'
				},
				...levels
			]
		}
	]);

	const rows = $derived(
		Object.keys(share)
			.filter((k) => k !== '*')
			.map((k) => principalOf(k, dir))
			// Groups first, then by name.
			.sort((a, b) =>
				a.kind === b.kind ? a.name.localeCompare(b.name) : a.kind === 'group' ? -1 : 1
			)
	);

	function subtitle(p: Principal): string {
		if (p.kind === 'group') return p.group.members ? membersText(p.group.members.length) : 'Group';
		if (p.kind === 'account') return groupNames(p.account, dir).join(', ') || 'Account';
		return '';
	}

	const pickable = $derived(
		principals(dir).filter((p) => !(p.key in share) && p.key !== `u${owner}`)
	);
	const pickGroups = $derived(
		[
			{
				label: 'Groups',
				options: pickable
					.filter((p) => p.kind === 'group')
					.map((p) => ({ value: p.key, label: p.name, description: subtitle(p) }))
			},
			{
				label: 'People',
				options: pickable
					.filter((p) => p.kind === 'account')
					.map((p) => ({ value: p.key, label: p.name, description: subtitle(p) }))
			}
		].filter((g) => g.options.length)
	);

	let picking = $state('');

	function add(key: string) {
		if (!key) return;
		share = { ...share, [key]: override ? NONE : RUN };
		picking = '';
	}

	function set(key: string, level: string) {
		if (!level) {
			const rest = { ...share };
			delete rest[key];
			share = rest;
		} else share = { ...share, [key]: Number(level) };
	}
</script>

<div class={['grid', compact ? 'gap-2' : 'gap-3']}>
	{#if pickGroups.length}
		<Select
			bind:value={picking}
			groups={pickGroups}
			placeholder="Add people or groups…"
			size={compact ? 'sm' : undefined}
			aria-label="Add people or groups"
			onchange={() => add(picking)}
		/>
	{:else if !dir}
		<p class="m-0 text-sm text-muted">Loading accounts…</p>
	{/if}

	<ul class="m-0 grid list-none gap-0 divide-y divide-border/70 p-0">
		{#each rows as p (p.key)}
			<li class="flex items-center gap-3 py-2">
				<Avatar name={p.name} size={compact ? 'sm' : 'md'} group={p.kind === 'group'} />
				<span class="grid min-w-0 flex-1">
					<span class="truncate text-sm font-medium">{p.name}</span>
					{#if !compact}<span class="truncate text-xs text-muted">{subtitle(p)}</span>{/if}
				</span>
				<div class={compact ? 'w-32' : 'w-36 sm:w-40'}>
					<Select
						size="sm"
						value={String(share[p.key])}
						groups={levelGroups}
						aria-label="Access of {p.name}"
						onchange={(e) => set(p.key, e.currentTarget.value)}
					/>
				</div>
				<Button
					size="icon"
					variant="ghost"
					class="size-8 shrink-0 text-muted"
					aria-label="Remove {p.name}"
					onclick={() => set(p.key, '')}
				>
					<X size={16} />
				</Button>
			</li>
		{/each}
		<li class="flex items-center gap-3 py-2">
			<span
				class={[
					'grid shrink-0 place-items-center rounded-full bg-surface-2 text-muted',
					compact ? 'size-7' : 'size-9'
				]}
				aria-hidden="true"
			>
				<Globe size={compact ? 14 : 16} />
			</span>
			<span class="grid min-w-0 flex-1">
				<span class="truncate text-sm font-medium">Everyone</span>
				{#if !compact}<span class="truncate text-xs text-muted">
						Every account of this hub
					</span>{/if}
			</span>
			<div class={compact ? 'w-32' : 'w-36 sm:w-40'}>
				<Select
					size="sm"
					value={share['*'] === undefined ? '' : String(share['*'])}
					groups={everyoneGroups}
					aria-label="Access of everyone"
					onchange={(e) => set('*', e.currentTarget.value)}
				/>
			</div>
			<span class="size-8 shrink-0" aria-hidden="true"></span>
		</li>
	</ul>
</div>
