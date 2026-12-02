<!--
  The account an automation or scene belongs to, for admins to change. Shows nothing for others, or
  when the hub has no other accounts (or none at all, without accounts).
-->
<script lang="ts">
	import { api, Select, session } from '#sdk/device-ui';
	import type { Account } from './matter';

	let { value = $bindable() }: { value?: number } = $props();

	/** Once: they don't change while the dialog is open. */
	let list = $state<Account[]>([]);
	if (session.admin)
		api<{ accounts: Account[] }>('/api/v1/auth/accounts').then(
			(r) => (list = r.accounts),
			() => {}
		);
</script>

{#if list.length > 1 && value !== undefined}
	<label class="grid gap-1 text-sm">
		<span class="text-muted">Owner – it runs with this account’s access</span>
		<Select
			value={String(value)}
			groups={[
				{
					label: '',
					options: list.map((a) => ({
						value: String(a.id),
						label: a.name,
						description: a.admin ? 'Admin' : undefined
					}))
				}
			]}
			onchange={({ currentTarget: { value: v } }) => (value = Number(v))}
		/>
	</label>
{/if}
