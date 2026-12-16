/**
 * Accounts and sign-in. No passwords: users sign in with a passkey or an emailed sign-in link,
 * both from @bztes/vibes-pwdless. The first account becomes admin.
 */
import { error } from '@sveltejs/kit';
import { and, count, eq, ne } from 'drizzle-orm';
import { getRequestEvent } from '$app/server';
import { ORIGIN } from '$app/env/private';
import { createAuth, normalizeEmail } from '@bztes/vibes-pwdless/server';
import { drizzleStore } from '@bztes/vibes-pwdless/server/drizzle';
import { db } from './db/index.ts';
import { credential, loginToken, session, user, type Role } from './db/schema.ts';
import { delivery, mailEmailChanged, mailSecret } from './mail.ts';
import { getSetting } from './settings.ts';

export interface SessionUser {
	id: string;
	email: string;
	name: string;
	role: Role;
}

const sessionUser = { id: user.id, email: user.email, name: user.name, role: user.role };

/** A user who may sign in (not disabled). */
async function activeUser(where: ReturnType<typeof eq>): Promise<SessionUser | null> {
	const [row] = await db
		.select(sessionUser)
		.from(user)
		.where(and(where, eq(user.disabled, false)));
	return row ?? null;
}

const base = createAuth<SessionUser>({
	appName: 'Materia',
	getRequestEvent,
	// from ORIGIN, never from the Host header; `pnpm dev` without it falls back to the request
	origin: () => ORIGIN ?? getRequestEvent().url.origin,
	store: drizzleStore(db, { session, loginToken, credential }),
	cookie: { name: 'espm_session' },
	users: {
		byId: (id) => activeUser(eq(user.id, id)),
		find: (email) => activeUser(eq(user.email, email)),
		normalize: normalizeEmail,
		passkeyName: (u) => ({ name: u.email, displayName: u.name || u.email })
	},
	sender: {
		channel: delivery,
		send: (to, { subject, text, log }) =>
			mailSecret(typeof to === 'string' ? { email: to, name: '' } : to, subject, text, log)
	},
	messages: { notLoggedIn: 'Please sign in.' }
});

export const auth = {
	...base,
	/** Every login method ends here: remembers when the user last signed in. */
	async startLogin(u: SessionUser) {
		await Promise.all([
			base.startLogin(u),
			db.update(user).set({ lastLoginAt: new Date() }).where(eq(user.id, u.id))
		]);
	}
};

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
			email: input.email,
			name: input.name,
			role: first ? 'admin' : (input.role ?? 'user')
		})
		.returning();
	return row;
}

/**
 * Points a user's sign-in links to a new address: signs them out everywhere (except
 * `keepSessionId`) and tells the old address.
 */
export async function setUserEmail(
	old: { id: string; email: string; name: string },
	email: string,
	keepSessionId?: string
) {
	await db.update(user).set({ email }).where(eq(user.id, old.id));
	await auth.signOutEverywhere(old.id, keepSessionId);
	void mailEmailChanged(old, email);
}

/** In remote functions and endpoints: the signed-in user, or 401. */
export const requireUser = auth.requireUserOr401;

/** Admin only: everyone else gets a 404, as if it didn't exist. */
export function requireAdmin(): SessionUser {
	const u = requireUser();
	if (u.role !== 'admin') error(404, 'Not found');
	return u;
}
