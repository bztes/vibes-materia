/**
 * Accounts and sessions. No passwords: users sign in with a passkey or an emailed sign-in link
 * (`passkey.ts`, `login-link.ts`). Sessions: a random cookie value, stored as its SHA-256 so a
 * leaked database doesn't leak sessions. The first account becomes admin.
 */
import { createHash, randomBytes } from 'node:crypto';
import { error } from '@sveltejs/kit';
import { and, count, eq, lt, ne } from 'drizzle-orm';
import { getRequestEvent } from '$app/server';
import { db } from './db/index.ts';
import { session, user, type Role } from './db/schema.ts';
import { getSetting } from './settings.ts';

export const SESSION_COOKIE = 'espm_session';
const SESSION_TTL = 30 * 86400_000;
/** Security changes (passkeys, email) need a sign-in or confirmation this recent. */
const VERIFIED_MS = 10 * 60_000;

export interface SessionUser {
	id: string;
	email: string;
	name: string;
	role: Role;
}

export const hashToken = (token: string) => createHash('sha256').update(token).digest('hex');
export const newToken = () => randomBytes(32).toString('base64url');

/** Only paths of this app, so `?to=` can't send anyone elsewhere. */
export const safeNext = (to: string | null | undefined) =>
	to && to.startsWith('/') && !to.startsWith('//') && !to.startsWith('/\\') ? to : '/';

/** `path`, carrying `next` along as `?to=` unless that is just the start page. */
export const withNext = (path: string, next: string) =>
	next === '/' ? path : `${path}?to=${encodeURIComponent(next)}`;

export async function userCount(): Promise<number> {
	const [row] = await db.select({ n: count() }).from(user);
	return row.n;
}

/** Sign-up is open while there is no account (whoever sets up the server becomes admin), then if allowed. */
export async function signUpOpen(): Promise<boolean> {
	return (await userCount()) === 0 || (await getSetting('signUpEnabled'));
}

/** True when no other user has this address. */
export async function emailFree(address: string, exceptUserId = '') {
	const [taken] = await db
		.select({ id: user.id })
		.from(user)
		.where(and(eq(user.email, address), ne(user.id, exceptUserId)));
	return !taken;
}

export async function createUser(input: { email: string; name: string; role?: Role }) {
	const first = (await userCount()) === 0;
	const [row] = await db
		.insert(user)
		.values({
			email: input.email.toLowerCase(),
			name: input.name,
			role: first ? 'admin' : (input.role ?? 'user')
		})
		.returning();
	return row;
}

// --- sessions ---------------------------------------------------------------

function setCookie(token: string, expiresAt: Date) {
	const { cookies, url } = getRequestEvent();
	cookies.set(SESSION_COOKIE, token, {
		path: '/',
		httpOnly: true,
		sameSite: 'lax',
		// plain http on the LAN works too (browsers drop secure cookies there, except on localhost)
		secure: url.protocol === 'https:',
		expires: expiresAt
	});
}

export const currentSessionId = () => {
	const token = getRequestEvent().cookies.get(SESSION_COOKIE);
	return token ? hashToken(token) : null;
};

/**
 * Every login method (sign-in link, passkey) ends here once the user is identified. False when
 * the account is disabled (or gone).
 */
export async function startLogin(userId: string): Promise<boolean> {
	const [found] = await db
		.select({ disabled: user.disabled })
		.from(user)
		.where(eq(user.id, userId));
	if (!found || found.disabled) return false;
	const token = newToken();
	const expiresAt = new Date(Date.now() + SESSION_TTL);
	await db
		.insert(session)
		.values({ id: hashToken(token), userId, expiresAt, verifiedAt: new Date() });
	await db.update(user).set({ lastLoginAt: new Date() }).where(eq(user.id, userId));
	setCookie(token, expiresAt);
	return true;
}

/** The user of a session cookie, if valid and not disabled. Extends sessions past half their life. */
export async function validateSession(token: string | undefined): Promise<SessionUser | undefined> {
	if (!token) return undefined;
	const id = hashToken(token);
	const [row] = await db
		.select({
			expiresAt: session.expiresAt,
			disabled: user.disabled,
			user: { id: user.id, email: user.email, name: user.name, role: user.role }
		})
		.from(session)
		.innerJoin(user, eq(session.userId, user.id))
		.where(eq(session.id, id));
	if (!row || row.disabled) return undefined;
	if (row.expiresAt.getTime() < Date.now()) {
		await db.delete(session).where(eq(session.id, id));
		return undefined;
	}
	// sliding expiration (the cookie too, or it still ends after the first ttl)
	if (row.expiresAt.getTime() - Date.now() < SESSION_TTL / 2) {
		const expiresAt = new Date(Date.now() + SESSION_TTL);
		await db.update(session).set({ expiresAt }).where(eq(session.id, id));
		setCookie(token, expiresAt);
	}
	return row.user;
}

export async function deleteExpiredSessions() {
	await db.delete(session).where(lt(session.expiresAt, new Date()));
}

export async function destroySession() {
	const id = currentSessionId();
	if (id) await db.delete(session).where(eq(session.id, id));
	getRequestEvent().cookies.delete(SESSION_COOKIE, { path: '/' });
}

/** Logs the user out on every device, except the session `keepId`. */
export async function endSessions(userId: string, keepId = '') {
	await db.delete(session).where(and(eq(session.userId, userId), ne(session.id, keepId)));
}

/** True when the user signed in or confirmed it's them within the last few minutes. */
export async function isRecentlyVerified() {
	const id = currentSessionId();
	if (!id) return false;
	const [row] = await db
		.select({ verifiedAt: session.verifiedAt })
		.from(session)
		.where(eq(session.id, id));
	return !!row?.verifiedAt && Date.now() - row.verifiedAt.getTime() < VERIFIED_MS;
}

/** For security changes: 403 `confirm-required` until the user confirms it's them. */
export async function requireRecentlyVerified() {
	if (!(await isRecentlyVerified())) error(403, 'confirm-required');
}

/** After "confirm it's you" (passkey or emailed code). */
export async function markVerified() {
	const id = currentSessionId();
	if (id) await db.update(session).set({ verifiedAt: new Date() }).where(eq(session.id, id));
}

/** In remote functions and endpoints: the signed-in user, or 401. */
export function requireUser(): SessionUser {
	const { locals } = getRequestEvent();
	if (!locals.user) error(401, 'Please sign in.');
	return locals.user;
}

/** Admin only: everyone else gets a 404, as if it didn't exist. */
export function requireAdmin(): SessionUser {
	const u = requireUser();
	if (u.role !== 'admin') error(404, 'Not found');
	return u;
}
