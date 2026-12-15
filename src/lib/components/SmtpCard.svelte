<!-- Admin: the mail server for sign-in links and confirmation codes. -->
<script lang="ts">
	import { getSmtp, saveSmtp, verifySmtp } from '#lib/remote/admin.remote.ts';
	import { Button, Card, Field, Input, Notice, Segmented } from '#lib/ui/index.ts';

	const saved = $derived(await getSmtp());

	/** The form (deeply reactive), reset to the saved settings whenever they change. */
	const smtp = $derived.by(() => {
		const form = $state(
			saved
				? { ...saved, username: saved.username ?? '' }
				: { host: '', port: 465, secure: true, username: '', password: '', from: '' }
		);
		return form;
	});

	let busy = $state<'save' | 'verify' | 'remove' | null>(null);
	let status = $state<{ tone: 'ok' | 'err'; text: string } | null>(null);

	const actions = {
		verify: async () => {
			await verifySmtp($state.snapshot(smtp));
			return 'Connected and signed in.';
		},
		save: async () => {
			await saveSmtp($state.snapshot(smtp));
			return 'Saved. Sign-in links are now sent by email.';
		},
		remove: async () => {
			await saveSmtp(null);
			return 'Removed. Sign-in links go to the server log again.';
		}
	};

	async function run(kind: keyof typeof actions) {
		busy = kind;
		status = null;
		try {
			status = { tone: 'ok', text: await actions[kind]() };
		} catch (e) {
			status = { tone: 'err', text: e instanceof Error ? e.message : String(e) };
		} finally {
			busy = null;
		}
	}

	function submit(e: SubmitEvent) {
		e.preventDefault();
		void run('save');
	}
</script>

<Card
	title="Email"
	description="Mail server for sign-in links and confirmation codes. Without one, they go to the server log."
>
	<form class="grid max-w-xl gap-4" onsubmit={submit}>
		<div class="grid grid-cols-[1fr_6rem] gap-3">
			<Field label="SMTP host" id="smtp-host">
				<Input id="smtp-host" bind:value={smtp.host} placeholder="smtp.example.com" required />
			</Field>
			<Field label="Port" id="smtp-port">
				<Input
					id="smtp-port"
					bind:value={smtp.port}
					oninput={() => {
						// the usual pairing: 465 = TLS, 587 = STARTTLS
						if (smtp.port === 465) smtp.secure = true;
						else if (smtp.port === 587) smtp.secure = false;
					}}
					type="number"
					min={1}
					max={65535}
					required
				/>
			</Field>
		</div>
		<Field
			label="Encryption"
			help={smtp.secure
				? 'Encrypted from the first byte.'
				: 'Starts in plain text and switches to TLS before signing in (required with a username).'}
		>
			<Segmented
				label="Encryption"
				options={[
					{ value: 'tls', label: 'TLS (port 465)' },
					{ value: 'starttls', label: 'STARTTLS (port 587)' }
				]}
				bind:value={
					() => (smtp.secure ? 'tls' : 'starttls'),
					(v) => {
						smtp.secure = v === 'tls';
						smtp.port = smtp.secure ? 465 : 587;
					}
				}
			/>
		</Field>
		<Field label="Username" id="smtp-user">
			<Input
				id="smtp-user"
				bind:value={smtp.username}
				autocomplete="off"
				placeholder="noreply@example.com"
			/>
		</Field>
		<Field label="Password" id="smtp-password">
			<Input
				id="smtp-password"
				bind:value={smtp.password}
				type="password"
				autocomplete="new-password"
			/>
		</Field>
		<Field label="Sender" id="smtp-from" help="Must be an address the login may send as.">
			<Input
				id="smtp-from"
				bind:value={smtp.from}
				placeholder="Materia <noreply@example.com>"
				required
			/>
		</Field>
		{#if status}<Notice tone={status.tone}>{status.text}</Notice>{/if}
		<div class="flex flex-wrap gap-2">
			<Button type="submit" variant="primary" disabled={!!busy}>Save</Button>
			<Button disabled={!!busy} onclick={() => run('verify')}>Test connection</Button>
			{#if saved}
				<Button variant="ghost" class="text-err" disabled={!!busy} onclick={() => run('remove')}
					>Remove</Button
				>
			{/if}
		</div>
	</form>
</Card>
