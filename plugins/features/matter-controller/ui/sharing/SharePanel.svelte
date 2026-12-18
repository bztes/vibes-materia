<!--
  The Sharing tab of a device's, scene's or automation's dialog: its owner and who else may view,
  run or edit it (full access), a device's endpoints their own; else who shared it with the account.
  The dialog adds `changes()` to the body of its Save, only what changed. A new owner is given by
  accounts with the capability of its kind.
-->
<script lang="ts" module>
	import type { Owned, ResourceKind, Share } from '../access';

	/** A device's endpoint, with its own shares. */
	export interface ShareEndpoint {
		id: number;
		label: string;
		share: Share;
	}

	const NOTE: Record<ResourceKind, string> = {
		device: 'Admins and accounts with the Devices capability have full access to every device.',
		scene:
			'A scene runs with the access of whoever runs it: devices they may not control are skipped.',
		automation: ''
	};
</script>

<script lang="ts">
	import ChevronDown from '@lucide/svelte/icons/chevron-down';
	import Info from '@lucide/svelte/icons/info';
	import { Avatar, Badge, Button, can, Select } from '#sdk/device-ui';
	import { untrack } from 'svelte';
	import { allowed, FULL, KIND_CAP } from '../access';
	import { directory } from './directory.svelte';
	import ShareList from './ShareList.svelte';
	import SharingRow from './SharingRow.svelte';

	let {
		item,
		kind,
		endpoints: endpoints0
	}: { item: Owned; kind: ResourceKind; endpoints?: ShareEndpoint[] } = $props();

	// Starts from the item; later changes of the props don't reset the form.
	const owner0 = untrack(() => item.ownerId ?? 0);
	const share0 = untrack(() => JSON.stringify(item.share ?? {}));
	const full = untrack(() => allowed(item.access, FULL));
	let share = $state<Share>(JSON.parse(share0));
	let owner = $state(owner0);
	const endpointShares0 = untrack(() => (endpoints0 ?? []).map((e) => JSON.stringify(e.share)));
	let endpoints = $state(
		untrack(() => (endpoints0 ?? []).map((e) => ({ ...e, share: { ...e.share } })))
	);
	let perEndpoint = $state(untrack(() => endpoints.some((e) => Object.keys(e.share).length)));
	let changingOwner = $state(false);
	const dir = $derived(directory().current);

	/** What to add to the dialog's save: only what changed. */
	export function changes(): { owner?: number; share?: Share; endpoints?: Record<number, Share> } {
		if (!full) return {};
		const changed = endpoints.filter((e, i) => JSON.stringify(e.share) !== endpointShares0[i]);
		return {
			owner: owner !== owner0 ? owner : undefined,
			share: JSON.stringify(share) !== share0 ? share : undefined,
			endpoints: changed.length
				? Object.fromEntries(changed.map((e) => [e.id, e.share]))
				: undefined
		};
	}

	const mayGiveAway = $derived(can(KIND_CAP[kind].name));
	const ownerName = $derived(
		owner === 0 ? 'admin' : (dir?.accounts.find((a) => a.id === owner)?.name ?? '…')
	);
	const ownerGroups = $derived([
		{
			label: '',
			options: (dir?.accounts ?? []).map((a) => ({ value: String(a.id), label: a.name }))
		}
	]);
	const note = NOTE[untrack(() => kind)];
</script>

{#if !full}
	<SharingRow {item} {kind} />
{:else}
	<div class="grid gap-5">
		<section class="grid gap-2">
			<h3 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">Owner</h3>
			<div class="flex items-center gap-3">
				<Avatar name={ownerName} solid />
				<span class="grid min-w-0 flex-1">
					<span class="flex items-center gap-2">
						<span class="truncate text-sm font-medium">{ownerName}</span>
						<Badge tone="accent">Full access</Badge>
					</span>
					<span class="text-xs text-muted">Shares, edits and deletes it</span>
				</span>
				{#if mayGiveAway && !changingOwner}
					<Button size="sm" variant="ghost" onclick={() => (changingOwner = true)}>Change</Button>
				{/if}
			</div>
			{#if changingOwner}
				<label class="grid gap-1 text-sm">
					<span class="text-muted">Give the {kind} to</span>
					<Select
						value={String(owner)}
						groups={ownerGroups}
						onchange={(e) => (owner = Number(e.currentTarget.value))}
					/>
				</label>
			{/if}
		</section>

		<section class="grid gap-2">
			<h3 class="m-0 text-xs font-semibold tracking-wide text-muted uppercase">Shared with</h3>
			<ShareList bind:share {dir} {kind} {owner} />
		</section>

		{#if endpoints.length > 1}
			<section class="grid gap-2 rounded-lg border border-border">
				<button
					type="button"
					class="flex cursor-pointer items-center gap-2 px-3 py-2.5 text-left text-sm font-medium"
					aria-expanded={perEndpoint}
					onclick={() => (perEndpoint = !perEndpoint)}
				>
					<span class="flex-1">Per part of the device ({endpoints.length})</span>
					<ChevronDown
						size={16}
						class={['shrink-0 text-muted transition-transform', perEndpoint && 'rotate-180']}
					/>
				</button>
				{#if perEndpoint}
					<div class="grid gap-4 border-t border-border px-3 pt-3 pb-3">
						<p class="m-0 text-xs text-muted">
							More or less for one part, e.g. one socket of a power strip. What isn’t set here comes
							from the device’s sharing. “No access” takes away only that one share: an account
							still gets what Everyone or its groups have.
						</p>
						{#each endpoints as ep (ep.id)}
							<div class="grid gap-1.5">
								<span class="text-sm font-medium">{ep.label}</span>
								<ShareList bind:share={ep.share} {dir} kind="device" {owner} override compact />
							</div>
						{/each}
					</div>
				{/if}
			</section>
		{/if}

		{#if note}
			<p class="m-0 flex gap-2 text-xs text-muted">
				<Info size={14} class="mt-px shrink-0" />{note}
			</p>
		{/if}
	</div>
{/if}
