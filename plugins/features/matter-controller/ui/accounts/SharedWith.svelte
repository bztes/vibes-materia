<!--
  What an account or a group gets: per device, scene and automation the level and why (shared with
  it directly, through a group, with everyone; owned; a capability for all of a kind). Only what the
  logged-in account may share shows – the hub tells it nothing about the rest. Read-only: sharing
  is changed on the thing itself.
-->
<script lang="ts">
	import Cpu from '@lucide/svelte/icons/cpu';
	import Sparkles from '@lucide/svelte/icons/sparkles';
	import Workflow from '@lucide/svelte/icons/workflow';
	import { Badge } from '#sdk/device-ui';
	import type { Capability } from '#sdk/types.ts';
	import type { Component } from 'svelte';
	import {
		EDIT,
		levelLabel,
		principalOf,
		KIND_CAP,
		type Directory,
		type Item,
		type Level,
		type ResourceKind
	} from '../access';

	let {
		keys,
		ownerId,
		caps = [],
		dir,
		devices,
		scenes,
		automations
	}: {
		/** Whose shares count: `u<id>`, its groups `g<id>`, `*`. */
		keys: string[];
		/** The account, for what it owns. */
		ownerId?: number;
		/** Its capabilities: full access to all of a kind. */
		caps?: Capability[];
		dir: Directory | undefined;
		devices?: Item[];
		scenes?: Item[];
		automations?: Item[];
	} = $props();

	interface Row {
		name: string;
		level: Level | 'owner';
		via?: string;
	}

	/** The best share for it, and through whom. */
	function rowOf(item: Item): Row | undefined {
		if (ownerId !== undefined && item.ownerId === ownerId)
			return { name: item.name, level: 'owner' };
		let best: { level: Level; key: string } | undefined;
		for (const key of keys) {
			const level = item.share?.[key];
			// The one giving the most bits (presets contain each other).
			if (level && (!best || (level | best.level) === level)) best = { level, key };
		}
		if (!best) return undefined;
		const via =
			best.key === '*'
				? 'everyone'
				: best.key.startsWith('g') && keys[0] !== best.key
					? principalOf(best.key, dir).name
					: undefined;
		return { name: item.name, level: best.level, via };
	}

	const ICONS: Record<ResourceKind, Component<{ size?: number; class?: string }>> = {
		device: Cpu,
		scene: Sparkles,
		automation: Workflow
	};

	const sections = $derived(
		(
			[
				['device', devices],
				['scene', scenes],
				['automation', automations]
			] as const
		).flatMap(([kind, items]) =>
			items
				? [
						{
							kind,
							title: KIND_CAP[kind].label,
							icon: ICONS[kind],
							all: caps.includes(KIND_CAP[kind].name),
							rows: items
								.map(rowOf)
								.filter((r): r is Row => !!r)
								.sort((a, b) => a.name.localeCompare(b.name))
						}
					]
				: []
		)
	);

	const label = (kind: ResourceKind, level: Row['level']) =>
		level === 'owner' ? 'Owner' : levelLabel(kind, level);
</script>

<div class="grid gap-4">
	{#each sections as s (s.kind)}
		<div class="grid gap-1.5">
			<h4
				class="m-0 flex items-center gap-1.5 text-xs font-semibold tracking-wide text-muted uppercase"
			>
				<s.icon size={14} />
				{s.title}
			</h4>
			{#if s.all}
				<p class="m-0 text-sm text-muted">
					All of them, with full access – the {s.title} capability.
				</p>
			{:else if s.rows.length}
				<ul class="m-0 grid list-none gap-0 divide-y divide-border/70 p-0">
					{#each s.rows as row, i (i)}
						<li class="flex items-center gap-3 py-2">
							<span class="min-w-0 flex-1 truncate text-sm">{row.name}</span>
							{#if row.via}<span class="truncate text-xs text-muted">via {row.via}</span>{/if}
							<Badge tone={row.level === 'owner' || row.level === EDIT ? 'accent' : 'neutral'}
								>{label(s.kind, row.level)}</Badge
							>
						</li>
					{/each}
				</ul>
			{:else}
				<p class="m-0 text-sm text-muted">Nothing shared.</p>
			{/if}
		</div>
	{/each}
	<p class="m-0 text-xs text-muted">
		Sharing is changed on each device, scene or automation (its settings, “Share”). Only what you
		may share is listed.
	</p>
</div>
