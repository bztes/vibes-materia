import { error } from '@sveltejs/kit';
import { ApiError, getToken } from '#sdk/device-ui';
import { pages } from '#device-ui/device.ts';
import { SESSION, whoami } from '#device-ui/lib/auth.ts';
import { visiblePages } from '#device-ui/lib/pages.ts';
import type { LayoutLoad } from './$types';

/** Everything in here needs somebody logged in; `+error.svelte` has the login form. */
export const load: LayoutLoad = async ({ depends }) => {
	depends(SESSION);
	if (!getToken()) error(401, 'Not logged in');
	const session = await whoami().catch((e) => {
		// Only the device turning the token down logs out; not reaching it for a moment doesn't.
		if (e instanceof ApiError && e.status < 500) error(401, 'Not logged in');
		error(503, 'Can’t reach the device');
	});
	return { session, pages: visiblePages(pages, session) };
};
