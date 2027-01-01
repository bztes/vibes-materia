<!-- A page of the device: its widgets; with several tabs (`#/admin/<tab>`) a segmented control above them. -->
<script lang="ts">
	import { Card } from '#sdk/device-ui';
	import type { PageProps } from './$types';

	let { data }: PageProps = $props();

	const { current, tab, widgets } = $derived(data);
</script>

{#if current.tabs.length > 1}
	<nav
		class="mb-5 flex w-fit max-w-full gap-0.5 overflow-x-auto rounded-lg border border-border bg-surface p-0.5"
		aria-label="{current.title} sections"
	>
		{#each current.tabs as t (t.slug)}
			<a
				href="#{current.path}/{t.slug}"
				aria-current={t === tab ? 'page' : undefined}
				class={[
					'rounded-md px-3 py-1.5 text-sm whitespace-nowrap',
					t === tab
						? 'bg-accent-soft font-medium text-accent'
						: 'text-muted hover:bg-surface-2 hover:text-fg'
				]}
			>
				{t.title}
			</a>
		{/each}
	</nav>
{/if}
<div class="grid gap-4 sm:grid-cols-2">
	{#each widgets as { widget, path } (widget)}
		{#if widget.plain}
			<div class="min-w-0 sm:col-span-2">
				<widget.component {...widget.props} {...path} />
			</div>
		{:else}
			<Card title={widget.title} wide={widget.wide}>
				<widget.component {...widget.props} {...path} />
			</Card>
		{/if}
	{/each}
</div>
