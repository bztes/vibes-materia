/**
 * Widget previews: every `stories.ts` of a plugin (and the platform), keyed by folder, and the device
 * API as they mock it.
 */
import { browser } from '$app/env';
import { page } from '$app/state';
import {
	getToken,
	setToken,
	type SpotStory,
	type Story,
	type ValueTargetStory
} from '#sdk/device-ui';
import { ADMIN_CAPABILITY, type CapabilityDef } from '#sdk/types.ts';

const modules = Object.entries(
	import.meta.glob<{
		default: Story[];
		parts?: Story[];
		spotStories?: SpotStory[];
		valueTargetStories?: ValueTargetStory[];
		capabilities?: CapabilityDef[];
	}>(['../../../../plugins/**/stories.ts', '../../../../src/lib/core/platform/stories.ts'], {
		eager: true
	})
)
	.map(
		([file, m]) => [file.replace(/^(\.\.\/)+(src\/lib\/core\/)?|\/stories\.ts$/g, ''), m] as const
	)
	.sort(([a], [b]) => a.localeCompare(b));

export const stories: Record<string, Story[]> = Object.fromEntries(
	modules.map(([dir, m]) => [dir, [...m.default, ...(m.parts ?? [])]])
);

/** Widget stories only (no `parts`): what the previews' pages show. */
export const widgetStories: Story[] = modules.flatMap(([, m]) => m.default);

/** What the plugins put into spots (`export const spotStories` of a `stories.ts`), on every preview. */
export const spotStories: SpotStory[] = modules.flatMap(([, m]) => m.spotStories ?? []);

/** What the plugins open for values (`export const valueTargetStories`), on every preview. */
export const valueTargetStories: ValueTargetStory[] = modules.flatMap(
	([, m]) => m.valueTargetStories ?? []
);

/** What the plugins declare (`export const capabilities`), with `admin`: the previews' hub has all. */
export const capabilityStories: CapabilityDef[] = [
	ADMIN_CAPABILITY,
	...modules.flatMap(([, m]) => m.capabilities ?? [])
];

export const storyHref = (dir: string, name: string) =>
	`#/components/${dir}/${encodeURIComponent(name)}`;

/** The story of a `storyHref`. */
export function storyOf(key: string): Story | undefined {
	const at = key.lastIndexOf('/');
	return stories[key.slice(0, at)]?.find((s) => s.name === key.slice(at + 1));
}

/** What the spot items and value targets fetch, under every story's own answers. */
const spotApi = Object.assign({}, ...[...spotStories, ...valueTargetStories].map((s) => s.api));
/** All mocks merged for the pages (first story wins). */
const pagesApi = Object.assign(
	{},
	spotApi,
	...Object.values(stories)
		.flatMap((list) => list.map((s) => s.api))
		.reverse()
);

/** What no story needs to say. */
const baseApi: Record<string, unknown> = {
	'/api/v1/info': {},
	'/api/v1/auth/me': {
		user: 'admin',
		id: 0,
		admin: true,
		caps: capabilityStories.map((c) => c.name)
	},
	'POST /api/v1/auth/links': { token: '9f2c41d07be35a68c1d4f0927a6b3e85', expiresIn: 600 },
	'POST /api/v1/auth/login': { token: 'preview' },
	'POST /api/v1/auth/link': { token: 'preview' },
	'/api/v1/auth/tokens': { tokens: [{ id: 1, name: 'Home Assistant', account: 0 }] },
	'POST /api/v1/auth/tokens': {
		id: 2,
		name: 'New',
		account: 0,
		token: 'mat_9f2c41d07be35a68c1d4f0927a6b3e85'
	}
};

/** Answer `/api/…` from the story shown (`#/components/…`), else from all of them, instead of the network. */
export function mockDevice() {
	if (!browser) return;
	if (!getToken()) setToken('preview');
	const original = window.fetch.bind(window);
	window.fetch = async (input, init) => {
		const url = new URL(input instanceof Request ? input.url : String(input), location.href);
		if (!url.pathname.startsWith('/api/v1/') || url.origin !== location.origin)
			return original(input, init);
		const method = (init?.method ?? 'GET').toUpperCase();
		const { page: at, path: key } = page.params as { page?: string; path?: string };
		const answers = {
			...baseApi,
			...(at === 'components' && key ? { ...spotApi, ...storyOf(key)?.api } : pagesApi)
		};
		await new Promise((r) => setTimeout(r, 120)); // feel like a device
		for (const route of [`${method} ${url.pathname}`, method === 'GET' ? url.pathname : ''])
			if (route && route in answers) {
				const a = answers[route];
				return Response.json(typeof a === 'function' ? a(url) : a);
			}
		if (method !== 'GET') return Response.json({ ok: true });
		return Response.json({ error: `${url.pathname} is not mocked by this story` }, { status: 404 });
	};
}
