/**
 * Passkeys (WebAuthn). A passkey is a whole login on its own: the device proves
 * possession and asks for a fingerprint, face or PIN (user verification).
 */
import { and, count, eq, sql } from 'drizzle-orm';
import {
	generateAuthenticationOptions,
	generateRegistrationOptions,
	verifyAuthenticationResponse,
	verifyRegistrationResponse,
	type AuthenticationResponseJSON,
	type RegistrationResponseJSON
} from '@simplewebauthn/server';
import { isoBase64URL, isoUint8Array } from '@simplewebauthn/server/helpers';
import { getRequestEvent } from '$app/server';
import { db } from './db/index.ts';
import { credential } from './db/schema.ts';
import { newToken } from './auth.ts';
import { appOrigin } from './origin.ts';
import { ExpiringMap } from './throttle.ts';

const RP_NAME = 'Materia';
const CHALLENGE_COOKIE = 'passkey_challenge';
const CHALLENGE_TTL = 5 * 60 * 1000;

/** The site the passkeys belong to: ORIGIN. */
export function relyingParty() {
	const origin = appOrigin();
	return { rpID: new URL(origin).hostname, origin };
}

/** WebAuthn user handle: the user id, so a device keeps one passkey per user. */
const userIdBytes = (userId: string) => isoUint8Array.fromUTF8String(userId);
export const userHandle = (userId: string) => isoBase64URL.fromBuffer(userIdBytes(userId));

// --- challenges ---------------------------------------------------------------
// Kept on the server (single process), the browser only gets a random key to it.
// Each challenge works once.

const pending = new ExpiringMap<{ challenge: string; userId: string | null }>(CHALLENGE_TTL);

function saveChallenge(challenge: string, userId: string | null) {
	const { cookies } = getRequestEvent();
	// a new ceremony replaces this browser's earlier one (e.g. the autofill request)
	const old = cookies.get(CHALLENGE_COOKIE);
	if (old) pending.delete(old);
	const key = newToken();
	pending.set(key, { challenge, userId });
	cookies.set(CHALLENGE_COOKIE, key, {
		path: '/',
		httpOnly: true,
		sameSite: 'strict',
		maxAge: CHALLENGE_TTL / 1000
	});
}

function takeChallenge(userId: string | null) {
	const { cookies } = getRequestEvent();
	const key = cookies.get(CHALLENGE_COOKIE);
	cookies.delete(CHALLENGE_COOKIE, { path: '/' });
	const p = key ? pending.take(key) : undefined;
	return p && p.userId === userId ? p.challenge : null;
}

// --- managing ---------------------------------------------------------------

const passkeysOf = (userId: string) =>
	and(eq(credential.userId, userId), eq(credential.type, 'passkey'));

const rowsOf = (userId: string) => db.select().from(credential).where(passkeysOf(userId));

/** The user's passkeys as WebAuthn credential descriptors. */
const descriptorsOf = async (userId: string) =>
	(await rowsOf(userId)).map((r) => ({ id: r.key, transports: r.data.transports }));

export async function listPasskeys(userId: string) {
	const rows = await rowsOf(userId);
	return rows
		.map((r) => ({
			id: r.id,
			name: r.data.name,
			backedUp: r.data.backedUp,
			createdAt: r.createdAt,
			lastUsedAt: r.lastUsedAt
		}))
		.sort((a, b) => a.createdAt.getTime() - b.createdAt.getTime());
}

/** Credential ids the user can still sign in with (for the browser's passkey list). */
export async function acceptedCredentialIds(userId: string) {
	return (await rowsOf(userId)).map((r) => r.key);
}

export async function removePasskey(userId: string, id: string) {
	await db.delete(credential).where(and(passkeysOf(userId), eq(credential.id, id)));
}

export async function renamePasskey(userId: string, id: string, name: string) {
	await db
		.update(credential)
		.set({ data: sql`json_set(${credential.data}, '$.name', ${name})` })
		.where(and(passkeysOf(userId), eq(credential.id, id)));
}

// --- registering ------------------------------------------------------------

export async function registrationOptions(user: { id: string; email: string; name: string }) {
	const { rpID } = relyingParty();
	const options = await generateRegistrationOptions({
		rpName: RP_NAME,
		rpID,
		userID: userIdBytes(user.id),
		userName: user.email,
		userDisplayName: user.name || user.email,
		attestationType: 'none',
		// the same device can't be added twice
		excludeCredentials: await descriptorsOf(user.id),
		authenticatorSelection: { residentKey: 'required', userVerification: 'required' }
	});
	saveChallenge(options.challenge, user.id);
	return options;
}

/** Stores the new passkey if the browser's answer checks out. Returns false otherwise. */
export async function finishRegistration(
	userId: string,
	response: RegistrationResponseJSON,
	name: string
) {
	const challenge = takeChallenge(userId);
	if (!challenge) return false;
	const { rpID, origin } = relyingParty();
	const result = await verifyRegistrationResponse({
		response,
		expectedChallenge: challenge,
		expectedOrigin: origin,
		expectedRPID: rpID,
		requireUserVerification: true
	}).catch(() => null);
	if (!result?.verified) return false;

	const { credential: cred, credentialBackedUp } = result.registrationInfo;
	await db.insert(credential).values({
		userId,
		type: 'passkey',
		key: cred.id,
		data: {
			publicKey: isoBase64URL.fromBuffer(cred.publicKey),
			counter: cred.counter,
			transports: cred.transports,
			backedUp: credentialBackedUp,
			name
		}
	});
	return true;
}

// --- signing in -------------------------------------------------------------

/**
 * Options for signing in: "pick any passkey of this site", as no user is known
 * yet. With a user (confirming it's them) only that user's passkeys.
 */
export async function authenticationOptions(userId: string | null = null) {
	const { rpID } = relyingParty();
	const options = await generateAuthenticationOptions({
		rpID,
		userVerification: 'required',
		allowCredentials: userId ? await descriptorsOf(userId) : undefined
	});
	saveChallenge(options.challenge, userId);
	return options;
}

/**
 * Checks a passkey sign-in (or, with `userId`, that user confirming it's them).
 * Returns the user id, `unknown` when the passkey isn't (or no longer)
 * registered here, or null when the check failed.
 */
export async function finishAuthentication(
	response: AuthenticationResponseJSON,
	userId: string | null = null
) {
	const challenge = takeChallenge(userId);
	if (!challenge) return null;
	const [row] = await db
		.select()
		.from(credential)
		.where(and(eq(credential.type, 'passkey'), eq(credential.key, response.id)));
	if (!row) return 'unknown' as const;
	if (userId && row.userId !== userId) return null;
	const data = row.data;

	const { rpID, origin } = relyingParty();
	const result = await verifyAuthenticationResponse({
		response,
		expectedChallenge: challenge,
		expectedOrigin: origin,
		expectedRPID: rpID,
		requireUserVerification: true,
		credential: {
			id: response.id,
			publicKey: isoBase64URL.toBuffer(data.publicKey),
			counter: data.counter,
			transports: data.transports
		}
	}).catch(() => null);
	if (!result?.verified) return null;

	const { newCounter, credentialBackedUp } = result.authenticationInfo;
	await db
		.update(credential)
		.set({
			data: { ...data, counter: newCounter, backedUp: credentialBackedUp },
			lastUsedAt: new Date()
		})
		.where(eq(credential.id, row.id));
	return row.userId;
}

// --- admin ------------------------------------------------------------------

/** For users who lost their devices: removes all their passkeys. */
export async function removeAllPasskeys(userId: string) {
	await db.delete(credential).where(passkeysOf(userId));
}

/** Number of passkeys per user. */
export async function passkeyCounts() {
	const rows = await db
		.select({ userId: credential.userId, n: count() })
		.from(credential)
		.where(eq(credential.type, 'passkey'))
		.groupBy(credential.userId);
	return new Map(rows.map((r) => [r.userId, r.n]));
}
