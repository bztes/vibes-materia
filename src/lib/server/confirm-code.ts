/**
 * "Confirm it's you" by email: a 6-digit code for the current session, for
 * security changes without a passkey at hand. Kept in memory (single process).
 */
import { randomInt } from 'node:crypto';
import { currentSessionId, hashToken, type SessionUser } from './auth.ts';
import { mailSecret } from './mail.ts';
import { ExpiringMap, Throttle, penalty } from './throttle.ts';

const TTL = 10 * 60_000;
const MAX_ATTEMPTS = 5;

const pending = new ExpiringMap<{ hash: string; attempts: number }>(TTL);
/** 5 codes in a row block a user for 15 minutes (no mail bombing). */
const sendThrottle = new Throttle(5, 15 * 60_000);

/** Mails a new code (replacing an older one). Returns how it was delivered, or minutes to wait. */
export async function mailConfirmCode(me: SessionUser) {
	const sessionId = currentSessionId();
	if (!sessionId) return { wait: 0, via: null };
	const wait = sendThrottle.attempt(me.id);
	if (wait > 0) return { wait, via: null };

	const code = String(randomInt(0, 1_000_000)).padStart(6, '0');
	pending.set(sessionId, { hash: hashToken(code), attempts: 0 });
	const via = await mailSecret(
		me,
		`Your confirmation code: ${code}`,
		`your code to confirm it's you in Materia is:\n\n${code}\n\nIt expires in 10 minutes. If you did not ask for it, someone may be using your session: sign out on that device.`,
		`Confirmation code for ${me.email} (valid 10 min): ${code}`
	);
	return { wait: 0, via };
}

/** Checks a code. A code works once; after 5 wrong tries a new one is needed. */
export async function checkConfirmCode(input: string) {
	const sessionId = currentSessionId() ?? '';
	const entry = pending.get(sessionId);
	const code = input.replace(/\s/g, '');
	if (entry && /^\d{6}$/.test(code) && hashToken(code) === entry.hash) {
		pending.delete(sessionId);
		return true;
	}
	await penalty();
	if (entry && ++entry.attempts >= MAX_ATTEMPTS) pending.delete(sessionId);
	return false;
}
