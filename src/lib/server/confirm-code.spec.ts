import { createHash } from 'node:crypto';
import { beforeEach, describe, expect, it, vi } from 'vitest';

const state = vi.hoisted(() => ({ session: 'session-a', code: '' }));

vi.mock('./auth.ts', () => ({
	currentSessionId: () => state.session,
	hashToken: (t: string) => createHash('sha256').update(t).digest('hex')
}));
vi.mock('./throttle.ts', async (orig) => ({
	...(await orig<typeof import('./throttle.ts')>()),
	penalty: async () => {}
}));
vi.mock('./mail.ts', () => ({
	mailSecret: (_to: unknown, _subject: string, text: string) => {
		state.code = text.match(/\d{6}/)![0];
		return Promise.resolve('email');
	}
}));

const { checkConfirmCode, mailConfirmCode } = await import('./confirm-code.ts');

let n = 0;
/** a fresh user each time, so the send throttle doesn't carry over */
const me = () => ({
	id: `u${++n}`,
	email: 'ann@example.com',
	name: 'Ann',
	role: 'user' as const
});
const wrong = () => (state.code === '000000' ? '111111' : '000000');

beforeEach(() => {
	state.session = 'session-a';
	vi.useRealTimers();
});

describe('confirmation codes', () => {
	it('accepts the mailed code once', async () => {
		expect(await mailConfirmCode(me())).toEqual({ wait: 0, via: 'email' });
		expect(await checkConfirmCode(` ${state.code.slice(0, 3)} ${state.code.slice(3)} `)).toBe(true);
		expect(await checkConfirmCode(state.code)).toBe(false);
	});

	it('only works in the session it was sent to', async () => {
		await mailConfirmCode(me());
		state.session = 'session-b';
		expect(await checkConfirmCode(state.code)).toBe(false);
	});

	it('is gone after 5 wrong tries', async () => {
		await mailConfirmCode(me());
		for (let i = 0; i < 5; i++) expect(await checkConfirmCode(wrong())).toBe(false);
		expect(await checkConfirmCode(state.code)).toBe(false);
	});

	it('expires after 10 minutes', async () => {
		vi.useFakeTimers({ toFake: ['Date'] });
		await mailConfirmCode(me());
		vi.setSystemTime(Date.now() + 10 * 60_000 + 1);
		expect(await checkConfirmCode(state.code)).toBe(false);
	});

	it('blocks the 6th code in a row', async () => {
		const user = me();
		for (let i = 0; i < 5; i++) expect((await mailConfirmCode(user)).wait).toBe(0);
		expect((await mailConfirmCode(user)).wait).toBe(15);
	});
});
