<!-- The page's one popup (`openPopup()`), rendered once at the root. -->
<script lang="ts">
	import Dialog from './Dialog.svelte';
	import { popup } from './popup.svelte';

	const shown = $derived(popup.current);
</script>

{#if shown}
	<Dialog bind:open={() => true, () => popup.close()} title={shown.title} wide={shown.wide}>
		<shown.component {...shown.props} />
	</Dialog>
{/if}
