import type { RemoteQuery } from '$app/server';

/**
 * A query, refreshed every `interval` ms while the component is mounted and the tab is visible
 * (undefined: no more). Create it during component initialisation.
 *
 * For anything that changes by itself, instead of `query.live`: that holds a connection, which Kit
 * only closes when the page's garbage is collected, and over HTTP/1.1 a browser has six per host –
 * for all its tabs. With those used up, the whole app hangs.
 */
export class PolledQuery<T> {
	readonly #query: RemoteQuery<T> | undefined;
	readonly #interval: number | undefined;

	constructor(query: () => RemoteQuery<T> | undefined, interval: (value: T) => number | undefined) {
		this.#query = $derived(query());
		this.#interval = $derived(this.#query?.ready ? interval(this.#query.current as T) : undefined);
		$effect(() => {
			const q = this.#query;
			const ms = this.#interval;
			if (!q || ms === undefined) return;
			// Skipped while one is under way: a slow server isn't asked faster than it answers.
			const timer = setInterval(() => {
				if (document.visibilityState === 'visible' && !q.loading) q.refresh().catch(() => {});
			}, ms);
			return () => clearInterval(timer);
		});
	}

	/** To `await`: the first value, then the latest one – a failed refresh keeps it. */
	get latest(): T | PromiseLike<T> | undefined {
		const q = this.#query;
		return q?.ready ? (q.current as T) : q;
	}
}
