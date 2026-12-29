<!--
  Scenes as tiles: a tap activates one, highlighted while the devices are as it sets them. Held
  (or right-clicked, Shift+Enter) one the account may change opens it for editing. One the account
  may only view is a plain tile.
-->
<script lang="ts">
	import Sparkles from '@lucide/svelte/icons/sparkles';
	import { errorText, Notice } from '#sdk/device-ui';
	import { allowed, EDIT, RUN } from '../access';
	import type { Scene } from '../automations';
	import { hold } from './hold';
	import { runScene } from './scenes';

	let {
		scenes,
		onedit,
		onactivated
	}: {
		scenes: Scene[];
		onedit: (scene: Scene) => void;
		/** After activating one, e.g. to refresh. */
		onactivated: () => Promise<unknown>;
	} = $props();

	let busy = $state(false);
	let status = $state<{ tone: 'err' | 'info'; text: string }>();

	async function activate(scene: Scene) {
		busy = true;
		status = undefined;
		try {
			const skipped = await runScene(scene.id);
			if (skipped)
				status = { tone: 'info', text: `${skipped} device(s) skipped: you may not control them.` };
			await onactivated();
		} catch (e) {
			status = { tone: 'err', text: errorText(e) };
		} finally {
			busy = false;
		}
	}
</script>

{#snippet content(scene: Scene)}
	<Sparkles size={18} class={['shrink-0', !scene.active && 'text-muted']} />
	<span class="line-clamp-2 min-w-0 flex-1 text-sm font-semibold">{scene.name}</span>
{/snippet}

{#if scenes.length}
	<div
		class="grid grid-cols-[repeat(auto-fill,minmax(9rem,1fr))] gap-2 sm:grid-cols-[repeat(auto-fill,minmax(12rem,1fr))]"
	>
		{#each scenes as scene (scene.id)}
			{const editable = $derived(allowed(scene.access, EDIT))}
			{const look = $derived(
				scene.active ? 'border-accent bg-accent text-accent-fg' : 'border-border bg-surface text-fg'
			)}
			{#if allowed(scene.access, RUN)}
				<button
					type="button"
					aria-pressed={scene.active}
					aria-keyshortcuts={editable ? 'Shift+Enter' : undefined}
					disabled={busy}
					title={(scene.active ? 'Active: the devices are as it sets them' : 'Activate') +
						(editable ? ' · hold to edit' : '')}
					class={[
						'flex min-h-16 touch-manipulation items-center gap-2.5 rounded-2xl border p-3 text-left shadow-card transition-colors select-none [-webkit-touch-callout:none] disabled:opacity-50',
						look,
						scene.active ? 'hover:bg-accent/90' : 'hover:bg-surface-2'
					]}
					onclick={() => activate(scene)}
					{@attach editable ? hold(() => onedit(scene)) : undefined}
				>
					{@render content(scene)}
				</button>
			{:else}
				<!-- View only: nothing to press. -->
				<div
					title={scene.active ? 'Active: the devices are as it sets them' : undefined}
					class={['flex min-h-16 items-center gap-2.5 rounded-2xl border p-3 shadow-card', look]}
				>
					{@render content(scene)}
				</div>
			{/if}
		{/each}
	</div>
{/if}
{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}
