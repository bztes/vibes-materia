/** The accounts and groups of the hub, loaded once when first needed (names for sharing). */
import { errorText } from '#sdk/device-ui';
import { loadDirectory, type Directory } from '../access';

const state = $state<{ current?: Directory; error?: string }>({});
let loaded = false;
let inflight: Promise<void> | undefined;

/** The directory, loading it the first time (`current` stays empty until it's there). */
export function directory() {
	if (!loaded) void refresh();
	return state;
}

/** Loads it again; joins a load that is underway. */
export function refresh(): Promise<void> {
	loaded = true;
	inflight ??= loadDirectory()
		.then(
			(d) => {
				state.current = d;
				state.error = undefined;
			},
			(e) => {
				state.error = errorText(e);
				loaded = false;
			}
		)
		.finally(() => (inflight = undefined));
	return inflight;
}
