<!--
  A device on the dashboard: its icon, beside it name and state, the state also told by the tile's
  look (see tiles.ts). A tap opens its controls; held (or right-clicked, Shift+Enter) its settings, where the
  account may edit it. A device with one switch is switched by a tap on its icon; on any other, a
  tap on the icon opens the controls too.
-->
<script lang="ts" module>
	import BatteryLow from '@lucide/svelte/icons/battery-low';
	import Blinds from '@lucide/svelte/icons/blinds';
	import Cpu from '@lucide/svelte/icons/cpu';
	import DoorClosed from '@lucide/svelte/icons/door-closed';
	import DoorOpen from '@lucide/svelte/icons/door-open';
	import Droplets from '@lucide/svelte/icons/droplets';
	import Fan from '@lucide/svelte/icons/fan';
	import Footprints from '@lucide/svelte/icons/footprints';
	import Gauge from '@lucide/svelte/icons/gauge';
	import Lightbulb from '@lucide/svelte/icons/lightbulb';
	import Lock from '@lucide/svelte/icons/lock';
	import LockOpen from '@lucide/svelte/icons/lock-open';
	import Plug from '@lucide/svelte/icons/plug';
	import Sun from '@lucide/svelte/icons/sun';
	import Thermometer from '@lucide/svelte/icons/thermometer';
	import ThermometerSun from '@lucide/svelte/icons/thermometer-sun';
	import WifiOff from '@lucide/svelte/icons/wifi-off';
	import type { Component } from 'svelte';
	import { Spot } from '#sdk/device-ui';
	import type { DeviceKind } from '../clusters';
	import { hold } from './hold';
	import { batteryTone, type Node } from '../matter';
	import type { Tile, TileTone } from './tiles';

	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	const ICONS: Record<DeviceKind, Component<any>> = {
		light: Lightbulb,
		plug: Plug,
		thermostat: ThermometerSun,
		fan: Fan,
		blinds: Blinds,
		lock: Lock,
		contact: DoorClosed,
		leak: Droplets,
		motion: Footprints,
		climate: Thermometer,
		solar: Sun,
		sensor: Gauge,
		device: Cpu
	};
	/** Kinds whose icon tells the warn tone: unlocked, open. */
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	const WARN_ICONS: Partial<Record<DeviceKind, Component<any>>> = {
		lock: LockOpen,
		contact: DoorOpen
	};

	const TILE: Record<TileTone, string> = {
		off: 'border-transparent bg-surface-2',
		on: 'border-border bg-surface shadow-card',
		active: 'border-border bg-surface shadow-card',
		light: 'border-transparent shadow-card',
		heat: 'border-transparent shadow-card',
		cool: 'border-transparent bg-info-soft shadow-card',
		warn: 'border-warn/60 bg-warn-soft shadow-card',
		alarm: 'border-err bg-err-soft shadow-card',
		offline: 'border-dashed border-border-strong bg-transparent'
	};
	const ICON: Record<TileTone, string> = {
		off: 'bg-border text-muted',
		on: 'bg-surface-2 text-muted',
		active: 'bg-accent text-accent-fg',
		light: 'text-fg dark:text-bg',
		heat: 'text-white',
		cool: 'bg-info text-surface',
		warn: 'bg-warn text-surface',
		alarm: 'bg-err text-surface',
		offline: 'bg-surface-2 text-muted'
	};
	const HEAT = 'oklch(0.7 0.16 50)';
</script>

<script lang="ts">
	let {
		node,
		tile: t,
		busy = false,
		onopen,
		onsettings,
		ontoggle
	}: {
		node: Node;
		tile: Tile;
		/** A switch sent from the icon is on its way. */
		busy?: boolean;
		onopen: () => void;
		/** Held: the device's settings. Missing: the account may not edit it. */
		onsettings?: () => void;
		/** The icon was tapped: switch `t.toggle` to `on`. */
		ontoggle: (on: boolean) => void;
	} = $props();

	const Icon = $derived((t.tone === 'warn' && WARN_ICONS[t.kind]) || ICONS[t.kind]);

	/** Colours that are the device's own, not a theme token: a light's, heating orange. */
	const tint = $derived(t.color ?? (t.tone === 'heat' ? HEAT : undefined));
	const battery = $derived(batteryTone(node));
	const title = $derived(
		[
			battery !== 'neutral' && `Battery low${node.battery != null ? ` (${node.battery} %)` : ''}`,
			'Show controls',
			onsettings && 'hold for settings'
		]
			.filter(Boolean)
			.join(' · ')
	);
</script>

{#snippet icon()}
	{const cls = $derived([
		'relative z-10 grid size-10 shrink-0 place-items-center rounded-full transition-[background-color,box-shadow]',
		ICON[t.tone]
	])}
	{const style = $derived(tint ? `background-color: ${tint}` : undefined)}
	{#if t.toggle}
		{const on = $derived(!!t.toggle.on)}
		<button
			type="button"
			class={[
				...cls,
				'cursor-pointer hover:ring-4 hover:ring-fg/10 focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-accent disabled:cursor-wait disabled:opacity-60'
			]}
			{style}
			aria-pressed={on}
			aria-label={`${node.name}: turn ${on ? 'off' : 'on'}`}
			title={on ? 'Turn off' : 'Turn on'}
			disabled={busy}
			onclick={() => ontoggle(!on)}
		>
			<Icon size={20} strokeWidth={1.75} />
		</button>
	{:else}
		<!-- Nothing to switch: a tap falls through to the tile, opening its controls. -->
		<span class={[...cls, 'pointer-events-none']} {style}>
			<Icon size={20} strokeWidth={1.75} />
		</span>
	{/if}
{/snippet}

{#snippet batteryLow()}
	<!-- On the icon's corner, so that name and state keep the tile's width. -->
	<span
		class={[
			'pointer-events-none absolute -right-1 -bottom-1 z-20 grid size-5 place-items-center rounded-full border border-surface',
			battery === 'err' ? 'bg-err text-surface' : 'bg-warn text-surface'
		]}
	>
		<BatteryLow size={12} />
		<span class="sr-only">Battery low</span>
	</span>
{/snippet}

{#snippet label()}
	<!-- The whole tile is this button: its ::after covers it, the icon sits above. -->
	<button
		type="button"
		class="block w-full min-w-0 cursor-pointer touch-manipulation text-left select-none [-webkit-touch-callout:none] after:absolute after:inset-0 after:rounded-2xl focus-visible:outline-none focus-visible:after:outline-2 focus-visible:after:-outline-offset-2 focus-visible:after:outline-accent"
		{title}
		aria-keyshortcuts={onsettings ? 'Shift+Enter' : undefined}
		onclick={onopen}
		{@attach onsettings ? hold(onsettings) : undefined}
	>
		<span
			class={[
				'line-clamp-2 text-sm leading-tight font-semibold wrap-anywhere',
				t.tone === 'offline' && 'text-muted'
			]}
		>
			{node.name}
		</span>
		<span
			class={[
				'mt-0.5 flex min-w-0 items-center gap-1 text-xs',
				t.tone === 'alarm'
					? 'font-semibold text-err'
					: t.tone === 'warn'
						? 'font-semibold'
						: 'text-muted'
			]}
		>
			{#if node.state === 'offline'}<WifiOff size={12} class="shrink-0" />{/if}
			<span class="truncate">{t.status}</span>
		</span>
	</button>
{/snippet}

<li
	class={[
		'relative flex min-w-0 gap-2.5 overflow-hidden rounded-2xl border px-3 transition-colors',
		TILE[t.tone],
		t.size === 'l' ? 'col-span-2 row-span-2 items-start py-3' : 'items-center py-2',
		t.size === 'm' && 'col-span-2'
	]}
	style={tint
		? `background-color: color-mix(in oklch, ${tint} 20%, var(--color-surface))`
		: undefined}
>
	<div class="relative shrink-0">
		{@render icon()}
		{#if battery !== 'neutral'}{@render batteryLow()}{/if}
	</div>
	<div class="grid min-w-0 flex-1 gap-1.5">
		{@render label()}
		{#if t.parts}
			<!-- Status only: the switches are in the controls. -->
			<ul
				class={[
					'm-0 grid list-none grid-cols-2 gap-1 p-0',
					t.size === 'm' && 'sm:auto-cols-fr sm:grid-flow-col sm:grid-cols-none'
				]}
			>
				{#each t.parts as p (p.ep.id)}
					<li
						class={[
							'flex min-w-0 items-center gap-1.5 rounded-lg px-2 py-0.5 text-xs font-semibold',
							p.on ? 'bg-accent-soft text-accent' : 'bg-surface-2 text-muted'
						]}
						title={`${p.label}: ${p.on ? 'on' : 'off'}`}
					>
						<span
							class={[
								'size-2 shrink-0 rounded-full',
								p.on ? 'bg-accent' : 'border-[1.5px] border-muted'
							]}
						></span>
						<span class="truncate">{p.label}</span>
					</li>
				{/each}
			</ul>
		{/if}
	</div>
	{#if t.big}<span class="shrink-0 text-2xl leading-none font-bold">{t.big}</span>{/if}
	<span class="relative z-10 flex shrink-0 items-center gap-1 empty:hidden">
		<Spot name="device-icons" context={{ node: node.id, name: node.name }} />
	</span>
	{#if t.bar != null}
		<span
			class="pointer-events-none absolute bottom-0 left-0 h-1 transition-[width]"
			style:width="{t.bar}%"
			style:background-color={tint ?? 'var(--color-accent)'}
		></span>
	{/if}
</li>
