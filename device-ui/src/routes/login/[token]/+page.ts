import { error } from '@sveltejs/kit';
import { getToken } from '#sdk/device-ui';
import { device } from '#device-ui/device.ts';
import { whoami } from '#device-ui/lib/auth.ts';
import type { PageLoad } from './$types';

/** A login link was opened, maybe by somebody logged in already (`user`). */
export const load: PageLoad = async () => {
	if (device.kind !== 'hub') error(404, 'Only hubs have accounts');
	const who = getToken() ? await whoami().catch(() => undefined) : undefined;
	return { user: who?.user };
};
