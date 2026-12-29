<!--
  The API tokens of an account (`/api/v1/auth/tokens`): the list with deleting each, and a new one,
  shown once. Rows for a card running edge to edge. No form of its own: it also sits in the account
  editor's.
-->
<script lang="ts">
	import KeyRound from '@lucide/svelte/icons/key-round';
	import { api, errorText } from './api';
	import Button from './Button.svelte';
	import ConfirmDialog from './ConfirmDialog.svelte';
	import CopyField from './CopyField.svelte';
	import Input from './Input.svelte';
	import Notice from './Notice.svelte';
	import { Poll } from './poll.svelte';

	interface ApiToken {
		id: number;
		name: string;
		account: number;
	}

	let { account }: { /** The account's id. */ account: number } = $props();

	const list = new Poll<{ tokens: ApiToken[] }>('/api/v1/auth/tokens', 60000);
	// Admins get everybody's.
	const tokens = $derived(list.current?.tokens.filter((t) => t.account === account) ?? []);
	let name = $state('');
	/** The new one, the only time it is shown. */
	let created = $state<{ name: string; token: string }>();
	let deleting = $state<ApiToken>();
	let asking = $state(false);
	let error = $state('');
	let busy = $state(false);

	async function run(action: () => Promise<void>) {
		if (busy) return;
		busy = true;
		error = '';
		try {
			await action();
			await list.refresh();
		} catch (e) {
			error = errorText(e);
		} finally {
			busy = false;
		}
	}

	const create = () =>
		run(async () => {
			created = undefined;
			created = await api<ApiToken & { token: string }>('/api/v1/auth/tokens', {
				body: { name: name.trim(), account }
			});
			name = '';
		});

	const remove = (t: ApiToken) =>
		run(async () => {
			await api(`/api/v1/auth/tokens/${t.id}`, { method: 'DELETE' });
			created = undefined;
		});

	function onkeydown(e: KeyboardEvent) {
		if (e.key !== 'Enter') return;
		e.preventDefault(); // not the form around it
		if (name.trim()) void create();
	}
</script>

<div class="divide-y divide-border">
	{#each tokens as t (t.id)}
		<div class="flex items-center gap-3 px-4 py-3 sm:px-5">
			<KeyRound size={18} class="shrink-0 text-muted" />
			<span class="min-w-0 flex-1 truncate text-sm font-medium">{t.name}</span>
			<Button
				size="sm"
				class="text-err"
				aria-label="Delete {t.name}"
				disabled={busy}
				onclick={() => ((deleting = t), (asking = true))}
			>
				Delete…
			</Button>
		</div>
	{/each}
	{#if created}
		<div class="grid gap-2 px-4 py-4 sm:px-5">
			<span class="text-sm font-medium">Token “{created.name}”</span>
			<CopyField value={created.token} label="API token" />
			<span class="text-xs text-muted">
				Shown only now. Send it as <code>Authorization: Bearer …</code>
			</span>
		</div>
	{/if}
	<div class="grid gap-2 px-4 py-4 sm:px-5">
		<div class="flex gap-2">
			<Input
				autocomplete="off"
				maxlength={31}
				placeholder="Home Assistant"
				aria-label="Name of the new API token"
				class="h-11 sm:h-9"
				bind:value={name}
				{onkeydown}
			/>
			<Button class="max-sm:h-11" disabled={busy || !name.trim()} onclick={create}>
				Create token
			</Button>
		</div>
		{#if error || list.error}<Notice tone="err">{error || list.error}</Notice>{/if}
	</div>
</div>

<ConfirmDialog
	bind:open={asking}
	title="Delete the token “{deleting?.name}”?"
	confirm="Delete"
	onconfirm={() => deleting && remove(deleting)}
>
	What uses it loses access to the hub right away.
</ConfirmDialog>
