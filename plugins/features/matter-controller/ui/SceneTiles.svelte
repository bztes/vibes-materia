<!--
  Scenes as tiles: a tap activates one, highlighted while the devices are as it sets them. Held
  (or right-clicked, Shift+Enter) one the account may change opens it for editing. One the account
  may only view is a plain tile.
-->
<script lang="ts">
	import Sparkles from '@lucide/svelte/icons/sparkles';
	import Users from '@lucide/svelte/icons/users';
	import { errorText, Notice } from '#sdk/device-ui';
	import { allowed, EDIT, isShared, RUN } from './access';
	import type { Scene } from './automations';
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
	<span class="flex w-full items-start gap-2">
		<Sparkles size={18} class="mt-0.5 shrink-0" />
		<span class="line-clamp-2 flex-1 text-base font-semibold">{scene.name}</span>
		{#if scene.mine && isShared(scene.share)}
			<Users size={14} class="mt-1 shrink-0 opacity-60" aria-label="Shared" />
		{/if}
	</span>
	<span class={['text-xs', scene.active ? 'opacity-80' : 'text-muted']}>
		{scene.active ? 'On' : `${scene.members.length} device(s)`}{#if !scene.mine}
			· {scene.owner}{/if}
	</span>
{/snippet}

{#if scenes.length}
	<div class="grid grid-cols-[repeat(auto-fill,minmax(9rem,1fr))] gap-2">
		{#each scenes as scene (scene.id)}
			{@const editable = allowed(scene.access, EDIT)}
			{@const look = scene.active
				? 'border-accent bg-accent text-accent-fg'
				: 'border-border bg-surface text-fg'}
			{#if allowed(scene.access, RUN)}
				<button
					type="button"
					aria-pressed={scene.active}
					aria-keyshortcuts={editable ? 'Shift+Enter' : undefined}
					disabled={busy}
					title={(scene.active ? 'Active: the devices are as it sets them' : 'Activate') +
						(editable ? ' · hold to edit' : '')}
					class={[
						'flex min-h-20 touch-manipulation flex-col items-start justify-between gap-2 rounded-xl border p-3 text-left transition-colors select-none [-webkit-touch-callout:none] disabled:opacity-50',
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
					class={[
						'flex min-h-20 flex-col items-start justify-between gap-2 rounded-xl border p-3',
						look
					]}
				>
					{@render content(scene)}
				</div>
			{/if}
		{/each}
	</div>
{/if}
{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}
