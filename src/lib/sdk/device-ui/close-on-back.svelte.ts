/**
 * Back closes the topmost open dialog instead of leaving the page (shallow routing): opening one adds
 * a history entry with the same address, and `page.state.dialogs` is how many are open there.
 */
import { goto, onNavigate } from '$app/navigation';
import { navigating, page } from '$app/state';
import { untrack } from 'svelte';

declare global {
	// eslint-disable-next-line @typescript-eslint/no-namespace -- how SvelteKit's types are extended
	namespace App {
		interface PageState {
			dialogs?: number;
		}
	}
}

/** What closes the open dialogs, the topmost last. */
let dialogs = $state.raw<(() => void)[]>([]);
/** The entry last seen, by its number of dialogs. */
let seen = 0;
/** The entry the history is on its way to, moved from here. */
let target: number | undefined;

/** Keeps the history at the entry for the open dialogs, or closes dialogs when Back left theirs. */
function follow() {
	const at = page.state.dialogs ?? 0;
	const open = dialogs.length;
	if (navigating.to) {
		// To a new entry (a dialog's or another page): goes on from there.
		seen = 0;
		target = undefined;
		return;
	}
	if (target !== undefined && at !== target) return;
	const back = target === undefined && at < seen;
	seen = at;
	target = undefined;
	if (back && open > at) {
		for (const close of dialogs.slice(at).reverse()) untrack(close);
	} else if (open > at) {
		target = at + 1;
		// Not `''`: that is the address without its hash, the route.
		void goto(location.href, { shallow: true, state: { dialogs: target } });
	} else if (open < at) {
		target = open;
		history.go(open - at);
	}
}
$effect.root(() => {
	$effect(follow);
});

/** For a dialog component: Back closes it, as does going to another page. */
export function closeOnBack(isOpen: () => boolean, close: () => void) {
	$effect(() => {
		if (!isOpen()) return;
		dialogs = [...untrack(() => dialogs), close];
		return () => (dialogs = dialogs.filter((d) => d !== close));
	});
	onNavigate(({ shallow }) => {
		if (!shallow && isOpen()) close();
	});
}
