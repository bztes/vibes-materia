<!-- The Build tab of a firmware: build, watch the log, download the images. -->
<script lang="ts">
	import Download from '@lucide/svelte/icons/download';
	import FileArchive from '@lucide/svelte/icons/file-archive';
	import Hammer from '@lucide/svelte/icons/hammer';
	import Square from '@lucide/svelte/icons/square';
	import Trash2 from '@lucide/svelte/icons/trash-2';
	import { resolve } from '$app/paths';
	import { cancelBuild, canBuild, deleteBuild, startBuild } from '#lib/remote/builds.remote.ts';
	import { Badge, Button, Card, Notice, button, relativeTime } from '#lib/ui/index.ts';
	import BuildLog from './BuildLog.svelte';
	import { followBuild, followBuilds, isOpen } from './builds.ts';

	let {
		firmwareId,
		blocked,
		dirty,
		nextVersion
	}: {
		firmwareId: string;
		blocked?: string;
		dirty: boolean;
		nextVersion: number;
	} = $props();

	const list = followBuilds(() => firmwareId);
	const builds = $derived((await list.latest) ?? []);
	const runnerReady = $derived(await canBuild());
	let picked = $state<string>();
	const selected = $derived(picked ?? builds[0]?.id);
	const followed = followBuild(() => selected);
	let error = $state('');
	let starting = $state(false);

	const statusTone = {
		queued: 'info',
		running: 'info',
		success: 'ok',
		failed: 'err',
		cancelled: 'neutral'
	} as const;

	async function build() {
		error = '';
		starting = true;
		try {
			const { id } = await startBuild(firmwareId);
			picked = id;
		} catch (e) {
			error = e instanceof Error ? e.message : String(e);
		} finally {
			starting = false;
		}
	}

	let confirmDelete = $state(false);
	let deleting = $state(false);

	async function remove(id: string) {
		error = '';
		deleting = true;
		try {
			await deleteBuild(id);
			// Don't fall back to a list that may still hold the deleted build.
			picked = builds.find((b) => b.id !== id)?.id;
		} catch (e) {
			error = e instanceof Error ? e.message : String(e);
		} finally {
			deleting = false;
			confirmDelete = false;
		}
	}

	const why = $derived(
		blocked ??
			(dirty
				? 'Saving the configuration…'
				: !runnerReady
					? 'No build runner is registered – an admin can see how to start one under Admin → Build runners.'
					: undefined)
	);
</script>

<div class="grid grid-cols-1 gap-6 lg:grid-cols-[minmax(0,1fr)_20rem]">
	<div class="grid min-w-0 grid-cols-1 content-start gap-6">
		<Card
			title="Build"
			description="Compiles the firmware of every board once, with ESP-IDF and esp-matter on a build runner. Devices get their own settings at install time; update each on its Firmware tab."
		>
			{#snippet actions()}
				<div class="flex gap-2">
					<a
						class={button({ size: 'sm' })}
						href={resolve('/firmware/[id]/source.zip', { id: firmwareId })}
						data-sveltekit-reload
						download
						title="The generated ESP-IDF projects, to build yourself"
					>
						<FileArchive size={15} />Sources
					</a>
					<Button size="sm" variant="primary" disabled={!!why || starting} onclick={build}>
						<Hammer size={15} />Build version {nextVersion}
					</Button>
				</div>
			{/snippet}
			{#if why}<Notice tone={blocked ? 'err' : 'info'}>{why}</Notice>{/if}
			{#if error}<div class="mt-3"><Notice tone="err">{error}</Notice></div>{/if}

			{const s = $derived(await followed.latest)}
			{#if s}
				<div class={['grid grid-cols-1 gap-4', why || error ? 'mt-4' : '']}>
					<div class="flex flex-wrap items-center gap-3">
						<span class="text-base font-semibold">Version {s.version}</span>
						<Badge tone={statusTone[s.status]}>
							{s.status}{s.status === 'queued' && s.queuePosition
								? ` · #${s.queuePosition}`
								: ''}{s.status === 'running' && s.step ? ` · ${s.step}` : ''}
						</Badge>
						<span class="text-xs text-muted">
							started {relativeTime(s.createdAt)}{s.finishedAt && s.startedAt
								? ` · took ${Math.round((+s.finishedAt - +s.startedAt) / 1000)} s`
								: ''}
						</span>
						{#if isOpen(s)}
							<Button size="sm" variant="ghost" class="ml-auto" onclick={() => cancelBuild(s.id)}>
								<Square size={14} />Cancel
							</Button>
						{:else}
							<Button
								size="sm"
								variant="ghost"
								class="ml-auto"
								disabled={confirmDelete || deleting}
								onclick={() => (confirmDelete = true)}
							>
								<Trash2 size={14} />Delete
							</Button>
						{/if}
					</div>
					{#if confirmDelete}
						<Notice tone="err">
							<div class="flex flex-wrap items-center gap-3">
								<span class="min-w-0 flex-1 basis-48">
									Delete version {s.version} with its images? Its deployment history goes too.
								</span>
								<div class="ml-auto flex gap-2">
									<Button
										variant="ghost"
										size="sm"
										disabled={deleting}
										onclick={() => (confirmDelete = false)}
									>
										Cancel
									</Button>
									<Button
										variant="danger"
										size="sm"
										disabled={deleting}
										onclick={() => remove(s.id)}
									>
										Yes, delete
									</Button>
								</div>
							</div>
						</Notice>
					{/if}
					{#if s.error}<Notice tone="err">{s.error}</Notice>{/if}
					<BuildLog lines={s.log} live={s.status === 'running'} />

					{#each s.slots as a (a.slot)}
						<div
							class="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-border p-4"
						>
							<div>
								<div class="font-semibold">
									{a.name}
									{#if a.viaMain}<span
											title="Flash it over USB once – after that the main board’s firmware carries it and flashes it over the wires when it changes."
										>
											<Badge>inside the main board’s firmware</Badge>
										</span>{:else if a.flashFirst}<Badge tone="warn">flash first</Badge>{/if}
								</div>
								<div class="text-xs text-muted">
									{a.chip} · {a.flashSize} flash · app {(a.appSize / 1024).toFixed(0)} KB{a.config
										? ' · without device settings'
										: ''}
								</div>
							</div>
							<div class="flex gap-2">
								<a
									class={button({ size: 'sm', variant: 'ghost' })}
									href="{resolve('/api/v1/firmware/[build]/[slot]/[file]', {
										build: s.id,
										slot: a.slot,
										file: a.merged
									})}?download"
									data-sveltekit-reload
								>
									<Download size={15} />merged.bin
								</a>
								<a
									class={button({ size: 'sm', variant: 'ghost' })}
									href="{resolve('/api/v1/firmware/[build]/[slot]/[file]', {
										build: s.id,
										slot: a.slot,
										file: a.app
									})}?download"
									data-sveltekit-reload
								>
									<Download size={15} />app.bin
								</a>
							</div>
						</div>
					{/each}
				</div>
			{:else}
				<p class="text-sm text-muted">No builds yet.</p>
			{/if}
		</Card>
	</div>

	<Card title="History" flush>
		<ul class="divide-y divide-border">
			{#each builds as b (b.id)}
				<li>
					<button
						type="button"
						onclick={() => {
							picked = b.id;
							confirmDelete = false;
						}}
						class={[
							'flex w-full items-center justify-between gap-2 px-5 py-2.5 text-left text-sm hover:bg-surface-2',
							b.id === selected && 'bg-accent-soft/50'
						]}
					>
						<span class="font-medium">Version {b.version}</span>
						<span class="flex items-center gap-2 text-xs text-muted">
							{relativeTime(b.createdAt)}
							<Badge tone={statusTone[b.status]}>{b.status}</Badge>
						</span>
					</button>
				</li>
			{:else}
				<li class="px-5 py-4 text-sm text-muted">No builds yet.</li>
			{/each}
		</ul>
	</Card>
</div>
