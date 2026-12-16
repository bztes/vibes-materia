import type { ServerInit } from '@sveltejs/kit/hooks';
import { auth } from '#lib/server/auth.ts';
import { initDb } from '#lib/server/db/index.ts';
import { startBuilder } from '#lib/server/builds/queue.ts';
import { initTunnels } from '#lib/server/tunnel/index.ts';

export const init: ServerInit = async () => {
	await initDb();
	initTunnels();
	const sweep = () => auth.cleanup().catch((e) => console.error('Session cleanup failed:', e));
	await sweep();
	setInterval(() => void sweep(), 60 * 60_000).unref();
	await startBuilder();
};

export const handle = auth.handle({
	/**
	 * Pages anyone may open. Device endpoints (`/api/v1`) authenticate with the device token;
	 * remote functions check the login themselves.
	 */
	public: ['/login/link', '/api/v1', '/health'],
	guestOnly: ['/login', '/signup']
});
