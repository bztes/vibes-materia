import * as v from 'valibot';
import { error, invalid, redirect } from '@sveltejs/kit';
import { eq } from 'drizzle-orm';
import { command, form, getRequestEvent, query } from '$app/server';
import {
	createUser,
	currentSessionId,
	destroySession,
	emailFree,
	isRecentlyVerified,
	markVerified,
	requireUser,
	safeNext,
	signUpOpen,
	startLogin,
	userCount
} from '#lib/server/auth.ts';
import { db } from '#lib/server/db/index.ts';
import { user } from '#lib/server/db/schema.ts';
import { checkConfirmCode, mailConfirmCode } from '#lib/server/confirm-code.ts';
import { redeemLoginLink, sendLoginLink, setUserEmail } from '#lib/server/login-link.ts';
import { penalty } from '#lib/server/throttle.ts';
import { email, name } from './schemas.ts';

const DISABLED = 'This account is disabled – ask an admin.';

export const getMe = query(async () => {
	const { locals } = getRequestEvent();
	return locals.user ?? null;
});

export const getSignUp = query(async () => ({
	open: await signUpOpen(),
	first: (await userCount()) === 0
}));

/** Sends a sign-in link to an email address. */
export const requestLoginLink = form(
	v.object({ email, to: v.optional(v.string()) }),
	async (data) => {
		const { wait, via } = await sendLoginLink(data.email, safeNext(data.to));
		if (wait > 0) invalid(`Too many sign-in links. Try again in ${wait} min.`);
		return { via };
	}
);

/** Second step of a sign-in link: the button on /login/link (mail scanners only GET it). */
export const useLoginLink = form(v.object({ token: v.string() }), async ({ token }) => {
	const found = await redeemLoginLink(token);
	if (!found) {
		await penalty();
		invalid('This link is used up or expired. Ask for a new one.');
	}
	if (!(await startLogin(found.userId))) invalid(DISABLED);
	redirect(303, safeNext(found.next));
});

/**
 * Creates an account. The first one (the admin) is signed in right away, to add a passkey. Later
 * ones (open sign-up) get a sign-in link, so the address has to be theirs; an address that
 * already has an account gets one too, so nobody can probe for accounts.
 */
export const signUp = form(
	v.object({ name, email, to: v.optional(v.string()) }),
	async ({ name, email, to }) => {
		if (!(await signUpOpen())) invalid('Sign-up is closed – ask an admin for an account.');
		const first = (await userCount()) === 0;
		if (first) {
			const created = await createUser({ email, name });
			console.log(`Created admin account ${email}`);
			await startLogin(created.id);
			redirect(303, '/settings');
		}
		if (await emailFree(email)) await createUser({ email, name });
		const { wait, via } = await sendLoginLink(email, safeNext(to));
		if (wait > 0) invalid(`Too many sign-in links. Try again in ${wait} min.`);
		return { via };
	}
);

export const signOut = form(async () => {
	await destroySession();
	redirect(303, '/login');
});

/** "Confirm it's you" by email: sends a 6-digit code. */
export const sendConfirmCode = command(async () => {
	const { wait, via } = await mailConfirmCode(requireUser());
	if (wait > 0) error(429, `Too many codes. Try again in ${wait} min.`);
	return { via };
});

export const confirmWithCode = command(v.string(), async (code) => {
	requireUser();
	if (!(await checkConfirmCode(code))) error(400, 'Wrong or expired code');
	await markVerified();
});

/**
 * Your name and email. A new email needs a recent sign-in or confirmation (code to the old
 * address or a passkey), so a stolen session can't redirect the sign-in links.
 */
export const updateAccount = form(v.object({ name, email }), async (data, issue) => {
	const me = requireUser();
	if (data.email !== me.email) {
		if (!(await emailFree(data.email, me.id)))
			invalid(issue.email('An account with this email exists.'));
		if (!(await isRecentlyVerified())) return { confirm: true };
	}
	if (data.name !== me.name)
		await db.update(user).set({ name: data.name }).where(eq(user.id, me.id));
	if (data.email !== me.email) await setUserEmail(me, data.email, currentSessionId() ?? '');
	void getMe().refresh();
	return { saved: true, emailChanged: data.email !== me.email };
});
