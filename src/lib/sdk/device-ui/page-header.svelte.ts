import { getContext, setContext, untrack, type Snippet } from 'svelte';

const KEY = Symbol('page-header');

export interface PageHeader {
	/** Of the widgets shown, in the order they asked: at the end of the page's header. */
	actions: Snippet[];
}

/** For the shell: widgets of the page may put actions into its header. */
export function providePageHeader(): PageHeader {
	const header = $state<PageHeader>({ actions: [] });
	setContext(KEY, header);
	return header;
}

/** Puts `actions` (e.g. a "+") into the page's header while the widget is shown; false if there is none. */
export function pageHeader(actions: Snippet): boolean {
	const header = getContext<PageHeader | undefined>(KEY);
	if (!header) return false;
	// Untracked: another widget's actions coming or going doesn't concern this one.
	$effect(() => {
		untrack(() => header.actions.push(actions));
		return () =>
			untrack(() => {
				const i = header.actions.indexOf(actions);
				if (i >= 0) header.actions.splice(i, 1);
			});
	});
	return true;
}
