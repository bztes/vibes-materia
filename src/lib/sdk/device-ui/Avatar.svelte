<!--
  A round avatar: the first letter of a name, or a group's icon.
-->
<script lang="ts" module>
	const SIZES = {
		xs: ['size-6 text-xs', 12],
		sm: ['size-7 text-xs', 14],
		md: ['size-9 text-sm', 16],
		lg: ['size-12 text-lg', 22],
		xl: ['size-16 text-2xl', 28]
	} as const;
</script>

<script lang="ts">
	import UsersRound from '@lucide/svelte/icons/users-round';
	import type { ClassValue } from 'svelte/elements';

	let {
		name,
		size = 'md',
		solid = false,
		group = false,
		class: cls
	}: {
		name: string;
		size?: keyof typeof SIZES;
		/** Accent background instead of the soft one. */
		solid?: boolean;
		/** A group: its icon instead of a letter. */
		group?: boolean;
		class?: ClassValue;
	} = $props();
</script>

<span
	class={[
		'grid shrink-0 place-items-center rounded-full font-semibold',
		SIZES[size][0],
		group
			? 'bg-info-soft text-info'
			: solid
				? 'bg-accent text-accent-fg'
				: 'bg-accent-soft text-accent',
		cls
	]}
	aria-hidden="true"
>
	{#if group}<UsersRound size={SIZES[size][1]} />{:else}{(name || '?')
			.slice(0, 1)
			.toUpperCase()}{/if}
</span>
