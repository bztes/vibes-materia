/**
 * Logging in and out. `load` of the `(app)` layout finds out who it is: after logging in, run it
 * again (`refreshAll`).
 */
import { invalidate } from '$app/navigation';
import { api, getToken, setToken, type Session } from '#sdk/device-ui';

export const SESSION = 'device:session';

export const whoami = () => api<Session>('/api/v1/auth/me');

/** Ends the session this browser had until now, if any. */
function endSession() {
	if (getToken()) api('/api/v1/auth/logout', { method: 'POST' }).catch(() => {});
}

async function startSession(path: string, body: object) {
	const { token } = await api<{ token: string }>(path, { body });
	endSession();
	setToken(token);
}

/** The built-in admin, with the password set in the app. */
export const login = (password: string) => startSession('/api/v1/auth/login', { password });

/** An account, with a login link. Uses it up; throws when it doesn't work (anymore). */
export const redeem = (link: string) => startSession('/api/v1/auth/link', { token: link });

/** The token is gone or worthless: the login form is next. */
export async function forget() {
	setToken('');
	await invalidate(SESSION);
}

export async function logout() {
	endSession();
	await forget();
}
