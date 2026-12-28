<!-- The own passkeys: add, rename, remove (adding and removing need "confirm it's you"). -->
<script lang="ts">
	import { onMount } from 'svelte';
	import { PasskeyManager } from '@bztes/vibes-pwdless/client';
	import CircleCheck from '@lucide/svelte/icons/circle-check';
	import Fingerprint from '@lucide/svelte/icons/fingerprint';
	import Pencil from '@lucide/svelte/icons/pencil';
	import Plus from '@lucide/svelte/icons/plus';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import {
		deletePasskey,
		finishPasskeyRegistration,
		getPasskeys,
		renamePasskey,
		startPasskeyRegistration
	} from '#lib/remote/auth.remote.ts';
	import { authMessages } from '#lib/auth-messages.ts';
	import { Badge, Button, Card, Dialog, Field, Input, Notice } from '#lib/ui/index.ts';
	import ConfirmIdentity from './ConfirmIdentity.svelte';

	const passkeys = $derived(await getPasskeys());
	const manager = new PasskeyManager(
		{ startPasskeyRegistration, finishPasskeyRegistration, renamePasskey, deletePasskey },
		{ messages: authMessages }
	);

	/** `manager.supported` is false until mounted: no warning during SSR. */
	let mounted = $state(false);
	onMount(() => {
		mounted = true;
	});

	type Passkey = (typeof passkeys)[number];

	// one dialog at a time: adding, renaming or removing
	let dialog = $state<
		| { kind: 'add' }
		| { kind: 'rename'; passkey: Passkey }
		| { kind: 'remove'; passkey: Passkey }
		| null
	>(null);
	let name = $state('');

	const titles = { add: 'Add a passkey', rename: 'Rename passkey', remove: 'Remove passkey' };

	function open(next: NonNullable<typeof dialog>) {
		dialog = next;
		manager.reset();
		name =
			next.kind === 'add' ? manager.defaultName() : next.kind === 'rename' ? next.passkey.name : '';
	}

	async function submit(current: NonNullable<typeof dialog>) {
		const ok =
			current.kind === 'add'
				? await manager.add(name)
				: current.kind === 'rename'
					? await manager.rename(current.passkey.id, name)
					: await manager.remove(current.passkey.id);
		if (ok) dialog = null;
	}

	const date = (d: Date) => d.toLocaleDateString(undefined, { dateStyle: 'medium' });
</script>

<Card
	title="Passkeys"
	description="Sign in with your fingerprint, face or device PIN instead of an email link."
	flush
>
	{#snippet actions()}
		{#if manager.supported}
			<Button size="sm" variant="primary" onclick={() => open({ kind: 'add' })}>
				<Plus size={15} />Add passkey
			</Button>
		{/if}
	{/snippet}
	{#if mounted && !manager.supported}
		<div class="border-b border-border px-5 py-3">
			<Notice tone="warn">
				This browser can’t use passkeys here (they need https or localhost).
			</Notice>
		</div>
	{/if}
	<ul class="m-0 list-none divide-y divide-border p-0">
		{#each passkeys as passkey (passkey.id)}
			<li class="flex items-center gap-3 px-5 py-3">
				<Fingerprint size={16} class="shrink-0 text-muted" />
				<div class="min-w-0 flex-1">
					<div class="truncate text-sm font-medium">{passkey.name}</div>
					<div class="truncate text-xs text-muted">
						Added {date(passkey.createdAt)} ·
						{passkey.lastUsedAt ? `last used ${date(passkey.lastUsedAt)}` : 'not used yet'}
					</div>
				</div>
				{#if passkey.backedUp}<Badge>synced</Badge>{/if}
				<Button
					variant="ghost"
					size="icon"
					aria-label="Rename {passkey.name}"
					title="Rename"
					onclick={() => open({ kind: 'rename', passkey })}
				>
					<Pencil size={15} />
				</Button>
				<Button
					variant="ghost"
					size="icon"
					class="text-err"
					aria-label="Remove {passkey.name}"
					title="Remove"
					onclick={() => open({ kind: 'remove', passkey })}
				>
					<Trash2 size={15} />
				</Button>
			</li>
		{:else}
			<li class="px-5 py-6 text-center text-sm text-muted">No passkeys yet.</li>
		{/each}
	</ul>
</Card>

<Dialog
	bind:open={() => !!dialog, (o) => !o && (dialog = null)}
	title={manager.confirm === 'ask' ? 'Confirm it’s you' : dialog ? titles[dialog.kind] : ''}
>
	{#if manager.confirm === 'ask'}
		<ConfirmIdentity onconfirmed={manager.confirmed} oncancel={() => (dialog = null)} />
	{:else if dialog}
		{const current = $derived(dialog)}
		<form
			class="grid gap-4"
			onsubmit={(e) => {
				e.preventDefault();
				void submit(current);
			}}
		>
			{#if manager.confirm === 'done'}
				<p class="m-0 flex items-center gap-2 text-sm text-ok">
					<CircleCheck size={16} /> Confirmed. Now {current.kind === 'add' ? 'add' : 'remove'} the passkey.
				</p>
			{/if}
			{#if current.kind === 'remove'}
				<p class="m-0 text-sm text-muted">
					You can no longer sign in with <strong class="text-fg">{current.passkey.name}</strong>.
					Sign-in links still work.
				</p>
			{:else}
				{#if current.kind === 'add'}
					<p class="m-0 text-sm text-muted">
						Your browser or password manager asks where to save it.
					</p>
				{/if}
				<Field label="Name" id="passkey-name" help="To tell your passkeys apart.">
					<Input id="passkey-name" bind:value={name} maxlength={60} required />
				</Field>
			{/if}
			{#if manager.error}<Notice tone="err">{manager.error}</Notice>{/if}
			<div class="flex justify-end gap-2">
				<Button onclick={() => (dialog = null)}>Cancel</Button>
				<Button
					type="submit"
					variant={current.kind === 'remove' ? 'danger' : 'primary'}
					disabled={manager.pending}
				>
					{current.kind === 'add' ? 'Add passkey' : current.kind === 'rename' ? 'Save' : 'Remove'}
				</Button>
			</div>
		</form>
	{/if}
</Dialog>
