import * as v from 'valibot';
import { invalid, redirect } from '@sveltejs/kit';
import { eq } from 'drizzle-orm';
import { command, form, query } from '$app/server';
import { createRemotes, safeNext } from '@bztes/vibes-pwdless/server';
import {
	auth,
	createUser,
	emailFree,
	requireUser,
	setUserEmail,
	signUpOpen,
	userCount
} from '#lib/server/auth.ts';
import { db } from '#lib/server/db/index.ts';
import { user } from '#lib/server/db/schema.ts';
import { email, name } from './schemas.ts';

export const {
	getMe,
	requestLoginLink,
	useLoginLink,
	logout,
	sendConfirmCode,
	confirmWithCode,
	startPasskeyConfirm,
	finishPasskeyConfirm,
	getPasskeys,
	startPasskeyRegistration,
	finishPasskeyRegistration,
	renamePasskey,
	deletePasskey,
	startPasskeyLogin,
	finishPasskeyLogin
} = createRemotes(auth, { command, form, query });

export const getSignUp = query(async () => ({
	open: await signUpOpen(),
	first: (await userCount()) === 0
}));

/**
 * Creates an account. The first one (the admin) is signed in right away, to add a passkey. Later
 * ones (open sign-up) get a sign-in link, so the address has to be theirs; an address that
 * already has an account gets one too, so nobody can probe for accounts.
 */
export const signUp = form(
	v.object({ name, email, to: v.optional(v.string()) }),
	async ({ name, email, to }) => {
		if (!(await signUpOpen())) invalid('Sign-up is closed – ask an admin for an account.');
		if ((await userCount()) === 0) {
			const created = await createUser({ email, name });
			console.log(`Created admin account ${email}`);
			await auth.startLogin(created);
			redirect(303, '/settings');
		}
		if (await emailFree(email)) await createUser({ email, name });
		const { wait, channel } = await auth.sendLoginLink(email, safeNext(to));
		if (!channel) invalid(auth.messages.tooManyLinks(wait));
		return { channel };
	}
);

/**
 * Your name and email. A new email needs a recent sign-in or confirmation (code to the old
 * address or a passkey), so a stolen session can't redirect the sign-in links.
 */
export const updateAccount = form(v.object({ name, email }), async (data, issue) => {
	const me = requireUser();
	if (data.email !== me.email) {
		if (!(await emailFree(data.email, me.id)))
			invalid(issue.email('An account with this email exists.'));
		if (!auth.isRecentlyVerified()) return { confirm: true };
	}
	if (data.name !== me.name)
		await db.update(user).set({ name: data.name }).where(eq(user.id, me.id));
	if (data.email !== me.email)
		await setUserEmail(me, data.email, auth.currentSessionId() ?? undefined);
	void getMe().refresh();
	return { saved: true, emailChanged: data.email !== me.email };
});
