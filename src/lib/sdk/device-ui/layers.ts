/**
 * Open dialogs as history entries: each one stacks an entry with the same address (its depth as
 * `history.state.layer`), so Back closes the topmost; one closed otherwise (button, Escape, the
 * backdrop) takes its entry back off. A navigation away (another hash) closes them all.
 */

interface Layer {
	close: () => void;
}

/** `stack[i]` owns the entry of layer `i + 1`. */
const stack: Layer[] = [];
/** A `history.go` of ours is under way: history moves once its `popstate` comes. */
let travelling = false;

const layerOf = (state: unknown) => (state as { layer?: number } | null)?.layer ?? 0;
/** The current entry's state with `layer` set (SvelteKit's own keys kept, for the dev page). */
const withLayer = (layer: number) => ({ ...(history.state as object | null), layer });

/** Brings the history entries in step with the stack: back past closed ones, then pushes for new. */
function sync() {
	if (travelling) return;
	const at = layerOf(history.state);
	if (at > stack.length) {
		travelling = true;
		history.go(stack.length - at);
	} else for (let n = at + 1; n <= stack.length; n++) history.pushState(withLayer(n), '');
}

if (typeof window !== 'undefined') {
	// A reload keeps the state of an entry whose dialog is gone.
	if (layerOf(history.state)) history.replaceState(withLayer(0), '');

	addEventListener('popstate', () => {
		if (travelling) travelling = false;
		else {
			// Back (or a hash link, its entry without a layer): close what lies above.
			const at = layerOf(history.state);
			for (const layer of stack.splice(at).reverse()) layer.close();
			// Forward onto an entry of a dialog closed since.
			if (at > stack.length) history.replaceState(withLayer(stack.length), '');
		}
		sync();
	});
}

/**
 * Stacks a history entry for something open (`close`: what Back does). Returns the function to
 * call once it closed some other way, which takes the entry off again (and closes any opened over it).
 */
export function openLayer(close: () => void): () => void {
	const layer: Layer = { close };
	stack.push(layer);
	sync();
	return () => {
		const i = stack.indexOf(layer);
		if (i < 0) return;
		for (const above of stack.splice(i).slice(1).reverse()) above.close();
		sync();
	};
}
