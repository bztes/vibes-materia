<script lang="ts">
	import Download from '@lucide/svelte/icons/download';
	import Upload from '@lucide/svelte/icons/upload';
	import ConfirmIdentity from '#lib/components/ConfirmIdentity.svelte';
	import ConfirmNewEmail from '#lib/components/ConfirmNewEmail.svelte';
	import PasskeysCard from '#lib/components/PasskeysCard.svelte';
	import { getMe, updateAccount } from '#lib/remote/auth.remote.ts';
	import { exportMySetup, importMySetup } from '#lib/remote/setup.remote.ts';
	import { Button, Card, Dialog, Field, Input, Notice } from '#lib/ui/index.ts';
	import { downloadSetup, importedText, pickSetupFile } from '#lib/ui/setup-file.ts';

	const me = $derived(await getMe());
	const { name, email } = updateAccount.fields;

	let accountForm = $state<HTMLFormElement>();
	/** Changing the email needs a recent sign-in, like adding a passkey. */
	let confirming = $state(false);
	/** A new email first has to be proven with the code sent there. */
	let enteringCode = $state(false);

	let busy = $state(false);
	let result = $state<{ ok: boolean; text: string }>();
	async function run(fn: () => Promise<unknown>) {
		busy = true;
		result = undefined;
		try {
			await fn();
		} catch (e) {
			result = { ok: false, text: e instanceof Error ? e.message : String(e) };
		} finally {
			busy = false;
		}
	}

	const exportSetup = () =>
		run(async () => downloadSetup(await exportMySetup(), me?.email ?? 'me'));
	const importSetup = () =>
		run(async () => {
			const setup = await pickSetupFile();
			if (setup !== undefined)
				result = { ok: true, text: importedText(await importMySetup(setup)) };
		});
</script>

<svelte:head><title>Settings – Materia</title></svelte:head>

<div class="border-b border-border bg-surface">
	<div class="mx-auto max-w-7xl px-4 py-6 sm:px-6">
		<h1 class="m-0 text-xl font-semibold tracking-tight">Settings</h1>
	</div>
</div>

<div class="mx-auto grid max-w-7xl gap-6 px-4 py-6 sm:px-6">
	{#if me}
		<Card title="Account" description="You sign in with your email; sign-in links go there.">
			<form
				bind:this={accountForm}
				{...updateAccount.enhance(async ({ submit }) => {
					if (!(await submit())) return;
					confirming = !!updateAccount.result?.confirm;
					enteringCode = !!updateAccount.result?.sentTo;
				})}
				class="grid max-w-sm gap-4"
			>
				{#if updateAccount.result?.saved}
					<Notice tone="ok">Saved.</Notice>
				{:else if updateAccount.result?.sentTo === me.email}
					<Notice tone="ok">Email changed. You were signed out on your other devices.</Notice>
				{/if}
				<Field label="Name" id="account-name" error={name.issues()?.[0]?.message}>
					<Input
						id="account-name"
						autocomplete="name"
						invalid={!!name.issues()}
						{...name.as('text', me.name)}
					/>
				</Field>
				<Field label="Email" id="account-email" error={email.issues()?.[0]?.message}>
					<Input
						id="account-email"
						autocomplete="email"
						invalid={!!email.issues()}
						{...email.as('email', me.email)}
					/>
				</Field>
				<div>
					<Button type="submit" variant="primary" disabled={!!updateAccount.pending}>Save</Button>
				</div>
			</form>
		</Card>
		<PasskeysCard />
	{/if}

	<Card
		title="Setup"
		description="Your locations, firmwares and devices as a file – to move them to another server."
	>
		{#if result}
			<Notice tone={result.ok ? 'ok' : 'err'}>{result.text}</Notice>
		{/if}
		<div class="mt-3 flex flex-wrap gap-2">
			<Button disabled={busy} onclick={exportSetup}><Download size={15} />Export</Button>
			<Button disabled={busy} onclick={importSetup}><Upload size={15} />Import</Button>
		</div>
		<p class="mt-3 mb-0 text-xs text-muted">
			The file holds the devices’ tokens – keep it private. Import adds to your account; the devices
			keep their tokens. To have them talk to this server, build and install their firmwares from
			here.
		</p>
	</Card>
</div>

<Dialog bind:open={confirming} title="Confirm it’s you">
	<ConfirmIdentity
		onconfirmed={() => {
			confirming = false;
			accountForm?.requestSubmit();
		}}
		oncancel={() => (confirming = false)}
	/>
</Dialog>

<Dialog bind:open={enteringCode} title="Confirm your new email">
	{#if updateAccount.result?.sentTo}
		<ConfirmNewEmail
			sentTo={updateAccount.result.sentTo}
			channel={updateAccount.result.channel}
			onconfirmed={() => (enteringCode = false)}
			oncancel={() => (enteringCode = false)}
		/>
	{/if}
</Dialog>
