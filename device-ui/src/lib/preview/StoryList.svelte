<!-- Every story by folder: a widget, or a component inside of one, on its own. -->
<script lang="ts">
	import { BackLink, Card, CodeBlock, SectionCard } from '#sdk/device-ui';
	import { stories, storyHref, storyOf } from './stories';

	let { key }: { key?: string } = $props();

	const story = $derived(key && storyOf(key));
</script>

{#if story}
	<div class="grid gap-4">
		<BackLink href="#/components">Components</BackLink>
		<div class="font-mono text-xs text-muted">{key}</div>
		{#key story}
			<!-- As wide as on a page of the device. -->
			<div class="grid gap-4 sm:grid-cols-2">
				{#if story.plain}
					<div class="min-w-0 sm:col-span-2"><story.component {...story.props} /></div>
				{:else}
					<Card title={story.name} wide={story.wide}><story.component {...story.props} /></Card>
				{/if}
			</div>
		{/key}
		{#if story.api}
			<details class="mt-6 text-xs">
				<summary class="cursor-pointer text-muted">Mocked API</summary>
				<CodeBlock class="mt-2">{JSON.stringify(story.api, null, 2)}</CodeBlock>
			</details>
		{/if}
	</div>
{:else}
	<div class="grid gap-4 md:grid-cols-2">
		{#each Object.entries(stories) as [dir, list] (dir)}
			<SectionCard title={dir}>
				<ul class="grid gap-1 text-sm">
					{#each list as story (story.name)}
						<li>
							<a href={storyHref(dir, story.name)} class="text-accent hover:underline">
								{story.name}
							</a>
						</li>
					{/each}
				</ul>
			</SectionCard>
		{/each}
	</div>
{/if}
