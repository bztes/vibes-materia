import { describe, expect, it, vi } from 'vitest';

vi.mock('$app/server', () => ({ getRequestEvent: () => ({}) }));
vi.mock('./db/index.ts', () => ({ db: {} }));
vi.mock('./settings.ts', () => ({ getSetting: () => undefined }));

const { safeNext, withNext } = await import('./auth.ts');

describe('safeNext', () => {
	it('keeps paths of this app', () => {
		expect(safeNext('/devices/abc?tab=general')).toBe('/devices/abc?tab=general');
	});

	it.each([null, undefined, '', 'https://evil.test', '//evil.test', '/\\evil.test', 'devices'])(
		'falls back to / for %s',
		(to) => {
			expect(safeNext(to)).toBe('/');
		}
	);
});

describe('withNext', () => {
	it('leaves out the start page', () => {
		expect(withNext('/login', '/')).toBe('/login');
	});

	it('carries other pages along', () => {
		expect(withNext('/login', '/admin?tab=users')).toBe('/login?to=%2Fadmin%3Ftab%3Dusers');
	});
});
