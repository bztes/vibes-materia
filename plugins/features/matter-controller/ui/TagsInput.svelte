<!--
  One field holding the tags as chips and the text of a new one after them: Enter, comma or leaving
  the field adds it, Backspace in the empty field removes the last one. Suggests `known` tags.
  Case-insensitive duplicates are dropped.
-->
<script lang="ts">
	import { badge, input } from '#sdk/device-ui';
	import { MAX_TAG_LEN } from './matter';

	let {
		tags = $bindable(),
		known = [],
		max = Infinity,
		id
	}: {
		tags: string[];
		/** Suggestions. */
		known?: string[];
		max?: number;
		/** Unique per page: names the suggestion list. */
		id: string;
	} = $props();

	let text = $state('');
	const full = $derived(tags.length >= max);

	function add() {
		const tag = text.trim().replaceAll(',', ' ').slice(0, MAX_TAG_LEN);
		if (tag && !full && !tags.some((t) => t.toLowerCase() === tag.toLowerCase()))
			tags = [...tags, tag];
		text = '';
	}

	function onkeydown(e: KeyboardEvent) {
		if (e.key === 'Enter' || e.key === ',') {
			e.preventDefault();
			add();
		} else if (e.key === 'Backspace' && !text && tags.length) {
			tags = tags.slice(0, -1);
		}
	}
</script>

<label
	for="{id}-input"
	class={input({
		class:
			'flex h-auto min-h-9 cursor-text flex-wrap items-center gap-1.5 px-1.5 py-1 focus-within:border-accent focus-within:ring-2 focus-within:ring-accent/25'
	})}
>
	{#each tags as tag (tag)}
		<span class={badge({ tone: 'accent', class: 'pr-1 pl-2.5' })}>
			{tag}
			<button
				type="button"
				class="grid size-4 place-items-center rounded-full hover:bg-accent/15"
				aria-label="Remove tag {tag}"
				onclick={() => (tags = tags.filter((t) => t !== tag))}>×</button
			>
		</span>
	{/each}
	<input
		id="{id}-input"
		class="h-6 min-w-24 flex-1 border-0 bg-transparent px-1 text-sm outline-none placeholder:text-muted/70"
		list={id}
		maxlength={MAX_TAG_LEN}
		placeholder={full ? '' : tags.length ? 'Add tag…' : 'Add tags…'}
		aria-label="Tags"
		bind:value={text}
		onblur={add}
		{onkeydown}
	/>
	<datalist {id}>
		{#each known.filter((t) => !tags.includes(t)) as t (t)}
			<option value={t}></option>
		{/each}
	</datalist>
</label>
