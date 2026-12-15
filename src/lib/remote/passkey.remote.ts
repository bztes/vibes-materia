import * as v from 'valibot';
import { error } from '@sveltejs/kit';
import { command, query } from '$app/server';
import {
	markVerified,
	requireRecentlyVerified,
	requireUser,
	safeNext,
	startLogin
} from '#lib/server/auth.ts';
import { penalty } from '#lib/server/throttle.ts';
import {
	acceptedCredentialIds,
	authenticationOptions,
	finishAuthentication,
	finishRegistration,
	listPasskeys,
	registrationOptions,
	relyingParty,
	removePasskey,
	renamePasskey,
	userHandle
} from '#lib/server/passkey.ts';
import type { AuthenticationResponseJSON, RegistrationResponseJSON } from '@simplewebauthn/server';

/** The browser's WebAuthn answer; @simplewebauthn checks the details. */
const webauthnResponse = <T>() =>
	v.custom<T>((r) => {
		const o = r as { id?: unknown; type?: unknown; response?: unknown } | null;
		return (
			typeof o === 'object' &&
			o !== null &&
			typeof o.id === 'string' &&
			o.type === 'public-key' &&
			typeof o.response === 'object'
		);
	}, 'Invalid passkey response');
const passkeyName = v.pipe(
	v.string(),
	v.trim(),
	v.nonEmpty('Give the passkey a name'),
	v.maxLength(60, 'At most 60 characters')
);

export const getPasskeys = query(async () => listPasskeys(requireUser().id));

/** What the browser needs to tidy up its passkey list (WebAuthn signals). */
async function signalInfo(userId: string) {
	return {
		rpID: relyingParty().rpID,
		userID: userHandle(userId),
		allAcceptedCredentialIds: await acceptedCredentialIds(userId)
	};
}

/**
 * Step 1 of adding a passkey. Needs a recent sign-in or confirmation, so
 * someone at an unattended, signed-in browser can't add their own passkey.
 */
export const startPasskeyRegistration = command(async () => {
	const me = requireUser();
	await requireRecentlyVerified();
	return registrationOptions(me);
});

/** Step 2: stores the passkey the browser created. */
export const finishPasskeyRegistration = command(
	v.object({ name: passkeyName, response: webauthnResponse<RegistrationResponseJSON>() }),
	async ({ name, response }) => {
		const me = requireUser();
		const ok = await finishRegistration(me.id, response, name);
		if (!ok) error(400, 'The passkey could not be verified. Try again.');
		void getPasskeys().refresh();
	}
);

/** "Confirm it's you" with one of your passkeys, step 1. */
export const startPasskeyConfirm = command(async () => authenticationOptions(requireUser().id));

/** Step 2: the passkey has to be one of yours. */
export const finishPasskeyConfirm = command(
	webauthnResponse<AuthenticationResponseJSON>(),
	async (response) => {
		const me = requireUser();
		if ((await finishAuthentication(response, me.id)) !== me.id) {
			await penalty();
			error(400, 'The passkey could not be verified');
		}
		await markVerified();
	}
);

export const renameUserPasskey = command(
	v.object({ id: v.string(), name: passkeyName }),
	async ({ id, name }) => {
		const me = requireUser();
		await renamePasskey(me.id, id, name);
		void getPasskeys().refresh();
	}
);

/** Removes a passkey (needs a recent confirmation, like adding). Returns what the browser needs to forget it too. */
export const deletePasskey = command(v.string(), async (id) => {
	const me = requireUser();
	await requireRecentlyVerified();
	await removePasskey(me.id, id);
	void getPasskeys().refresh();
	return signalInfo(me.id);
});

/** Step 1 of signing in with a passkey (works without a login). */
export const startPasskeyLogin = command(async () => authenticationOptions());

/** Step 2: checks the passkey and starts a session. Returns where to go; commands can't redirect. */
export const finishPasskeyLogin = command(
	v.object({
		response: webauthnResponse<AuthenticationResponseJSON>(),
		to: v.optional(v.string())
	}),
	async ({ response, to }) => {
		const result = await finishAuthentication(response);
		if (result === null || result === 'unknown') {
			await penalty();
			// tells the browser to drop a passkey this site no longer knows
			error(400, result === 'unknown' ? 'unknown-passkey' : 'The passkey could not be verified');
		}
		if (!(await startLogin(result))) error(403, 'This account is disabled – ask an admin.');
		return { location: safeNext(to) };
	}
);
