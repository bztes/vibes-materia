import { describe, expect, it } from 'vitest';
import { pathProps, visiblePages } from './pages';
import type { DevicePage, Widget } from './types';

const widget = (title: string, more: Partial<Widget> = {}): Widget => ({
	title,
	props: {},
	component: (() => {}) as unknown as Widget['component'],
	...more
});
const pages: DevicePage[] = [
	{ id: 'dashboard', title: 'Dashboard', path: '/', widgets: [widget('A', { access: 'account' })] },
	{
		id: 'settings',
		title: 'Admin',
		path: '/admin',
		widgets: [
			widget('Name', { tab: 'Settings' }),
			widget('Paired', { tab: 'My devices', access: 'devices' }),
			widget('Password', { tab: 'Settings' })
		]
	}
];
const session = { user: 'anna', id: 3, admin: false, caps: [] as string[] };
const seen = (caps: string[], admin = false) =>
	visiblePages(pages, { ...session, caps, admin }).map((p) => [
		p.path,
		p.tabs.map((t) => [t.slug, t.widgets.map((w) => w.title)])
	]);

describe('visiblePages', () => {
	it('groups widgets into tabs', () => {
		expect(seen([], true)).toEqual([
			['/', [['general', ['A']]]],
			[
				'/admin',
				[
					['settings', ['Name', 'Password']],
					['my-devices', ['Paired']]
				]
			]
		]);
	});

	it('leaves out what the account may not see', () => {
		expect(seen([])).toEqual([['/', [['general', ['A']]]]]);
		expect(seen(['devices'])[1]).toEqual(['/admin', [['my-devices', ['Paired']]]]);
	});
});

describe('pathProps', () => {
	const accounts = widget('Accounts', { paths: ['[account]', 'group/[group]'] });

	it('names the parts of the address', () => {
		expect(pathProps(accounts, '3')).toEqual({ account: '3' });
		expect(pathProps(accounts, 'group/2')).toEqual({ group: '2' });
	});

	it('takes slashes with [...name] only', () => {
		const history = widget('History', { paths: ['[...device]'] });
		expect(pathProps(history, 'a1b2/node-18')).toEqual({ device: 'a1b2/node-18' });
		expect(pathProps(accounts, 'other/2')).toBeUndefined();
	});

	it('has none for a widget without paths', () => {
		expect(pathProps(widget('Name'), '3')).toBeUndefined();
	});
});
