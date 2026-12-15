import { redirect } from '@sveltejs/kit';
import type { Handle, ServerInit } from '@sveltejs/kit/hooks';
import {
	deleteExpiredSessions,
	SESSION_COOKIE,
	validateSession,
	withNext
} from '#lib/server/auth.ts';
import { initDb } from '#lib/server/db/index.ts';
import { deleteExpiredLoginLinks } from '#lib/server/login-link.ts';
import { startBuilder } from '#lib/server/builds/queue.ts';
import { initTunnels } from '#lib/server/tunnel/index.ts';

export const init: ServerInit = async () => {
	await initDb();
	initTunnels();
	const sweep = () =>
		Promise.all([deleteExpiredSessions(), deleteExpiredLoginLinks()]).catch((e) =>
			console.error('Session cleanup failed:', e)
		);
	await sweep();
	setInterval(() => void sweep(), 60 * 60_000).unref();
	await startBuilder();
};

/** Pages anyone may open. Device endpoints (`/api/v1`) authenticate with the device token. */
const PUBLIC = [
	/^\/login\/link\/?$/,
	/^\/api\/v1\//,
	/^\/_app\//,
	/^\/favicon/,
	/^\/robots\.txt$/,
	/^\/health$/
];
/** Pages for signed-out visitors; signed-in users are sent home. */
const GUEST_ONLY = [/^\/login\/?$/, /^\/signup\/?$/];

export const handle: Handle = async ({ event, resolve }) => {
	event.locals.user = await validateSession(event.cookies.get(SESSION_COOKIE));
	const path = event.url.pathname;
	// pages only: remote functions check the login themselves
	if (
		event.request.method === 'GET' &&
		!event.isRemoteRequest &&
		!PUBLIC.some((p) => p.test(path))
	) {
		const guestOnly = GUEST_ONLY.some((p) => p.test(path));
		if (event.locals.user) {
			if (guestOnly) redirect(303, '/');
		} else if (!guestOnly) {
			// come back here after signing in
			redirect(303, withNext('/login', path + event.url.search));
		}
	}
	return resolve(event);
};
