import { describe, expect, it } from 'vitest';
import { loginToken } from './login-link';

const TOKEN = '9f2c41d07be35a68c1d4f0927a6b3e85';

describe('loginToken', () => {
	it('takes a link or the token alone', () => {
		expect(loginToken(`http://hub.lan/#/login?token=${TOKEN}`)).toBe(TOKEN);
		expect(loginToken(` ${TOKEN}\n`)).toBe(TOKEN);
	});

	it('takes nothing else', () => {
		expect(loginToken('')).toBeUndefined();
		expect(loginToken('http://hub.lan/')).toBeUndefined();
		expect(loginToken(TOKEN.slice(1))).toBeUndefined();
		expect(loginToken(`${TOKEN}0`)).toBeUndefined();
	});
});
