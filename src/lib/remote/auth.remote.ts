import * as v from 'valibot';
import { invalid, redirect } from '@sveltejs/kit';
import { eq } from 'drizzle-orm';
import { command, form, query } from '$app/server';
import { createRemotes, safeNext, type Channel } from '@bztes/vibes-pwdless/server';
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
 * address or a passkey), so a stolen session can't redirect the sign-in links. It only changes
 * once the code sent to the new address is entered, see `confirmNewEmail`.
 */
export const updateAccount = form(v.object({ name, email }), async (data, issue) => {
	const me = requireUser();
	let channel: Channel | null = null;
	if (data.email !== me.email) {
		if (!auth.isRecentlyVerified()) return { confirm: true };
		const sent = await auth.sendSignInIdCode(data.email);
		if (!sent.channel) invalid(issue.email(auth.messages.tooManyCodes(sent.wait)));
		channel = sent.channel;
	}
	if (data.name !== me.name) {
		await db.update(user).set({ name: data.name }).where(eq(user.id, me.id));
		// getMe returns the user the hook loaded before this change
		me.name = data.name;
	}
	void getMe().refresh();
	return channel ? { sentTo: data.email, channel } : { saved: true };
});

/** The code from the new address proves it's theirs: sign-in links go there from now on. */
export const confirmNewEmail = form(v.object({ code: v.string() }), async ({ code }, issue) => {
	const me = requireUser();
	const email = await auth.checkSignInIdCode(code);
	if (!email) invalid(issue.code(auth.messages.wrongCode));
	// only now, so nobody can probe for accounts
	if (!(await emailFree(email, me.id))) invalid(issue.code('An account with this email exists.'));
	await setUserEmail({ ...me }, email, auth.currentSessionId() ?? undefined);
	// getMe returns the user the hook loaded before this change
	me.email = email;
	void getMe().refresh();
});
