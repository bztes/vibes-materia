<!-- Whose the thing is and who it is shared with, or how it is shared with the account. -->
<script lang="ts">
	import Lock from '@lucide/svelte/icons/lock';
	import Users from '@lucide/svelte/icons/users';
	import {
		allowed,
		FULL,
		isShared,
		levelLabel,
		type Owned,
		type ResourceKind,
		shareSummary,
		VIEW
	} from '../access';
	import { directory } from './directory.svelte';

	let {
		item,
		kind
	}: {
		item: Owned;
		kind: ResourceKind;
	} = $props();

	const full = $derived(allowed(item.access, FULL));
	const shared = $derived(isShared(item.share));
	const text = $derived.by(() => {
		const owner = item.mine ? 'You' : (item.owner ?? 'admin');
		if (full)
			return `${owner} · ${shared ? `shared with ${shareSummary(item.share, directory().current)}` : 'not shared'}`;
		return `${owner} shared it with you · ${levelLabel(kind, item.access || VIEW).toLowerCase()}`;
	});
</script>

<div class="flex items-center gap-3 rounded-lg bg-surface-2/70 px-3 py-2">
	<span
		class={[
			'grid size-8 shrink-0 place-items-center rounded-full',
			shared ? 'bg-info-soft text-info' : 'bg-surface text-muted'
		]}
		aria-hidden="true"
	>
		{#if shared}<Users size={15} />{:else}<Lock size={15} />{/if}
	</span>
	<span class="min-w-0 flex-1 truncate text-sm text-muted">{text}</span>
</div>
