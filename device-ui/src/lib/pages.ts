import { allows, type Session } from '#sdk/device-ui';
import type { DevicePage, VisiblePage, Widget } from './types';

const slug = (tab: string) => tab.toLowerCase().replace(/[^a-z0-9]+/g, '-');

/** A page's widgets by tab, the tabs in the order of their first widget. */
function tabsOf(widgets: Widget[]): VisiblePage['tabs'] {
	const tabs = Map.groupBy(widgets, (w) => w.tab ?? 'General');
	return [...tabs].map(([title, widgets]) => ({ title, slug: slug(title), widgets }));
}

/** The pages with something on them for this account, and what that is. */
export const visiblePages = (pages: DevicePage[], session: Session): VisiblePage[] =>
	pages
		.map(({ widgets, ...page }) => ({
			...page,
			tabs: tabsOf(widgets.filter((w) => allows(session, w.access ?? 'admin')))
		}))
		.filter((page) => page.tabs.length);

/**
 * The props a widget gets from `path`, the address below its page: `{ group: '2' }` for `group/2`
 * with `group/[group]`. Undefined: none of its `paths`.
 */
export function pathProps(
	{ paths = [] }: Widget,
	path: string
): Record<string, string> | undefined {
	for (const pattern of paths) {
		const regex = pattern.replace(
			/\[(\.\.\.)?(\w+)\]/g,
			(_, rest, name) => `(?<${name}>${rest ? '.+' : '[^/]+'})`
		);
		const match = path.match(`^${regex}$`);
		if (match) return { ...match.groups };
	}
}
