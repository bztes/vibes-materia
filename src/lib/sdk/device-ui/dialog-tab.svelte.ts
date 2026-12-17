/** The tabs of a `Dialog`: which one shows, for its `DialogTab`s. */
import { getContext, setContext, type Component } from 'svelte';

export interface DialogTabDef {
	id: string;
	label: string;
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	icon?: Component<any>;
}

const KEY = Symbol('dialog-tab');

/** `current()`: the tab shown, `undefined` without tabs (every `DialogTab` shows). */
export const provideDialogTab = (current: () => string | undefined) => setContext(KEY, current);

export const dialogTab = () => getContext<(() => string | undefined) | undefined>(KEY);
