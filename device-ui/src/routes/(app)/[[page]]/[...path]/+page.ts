import { error, redirect } from '@sveltejs/kit';
import { pathProps } from '#device-ui/lib/pages.ts';
import type { PageLoad } from './$types';

/** `#/` is the dashboard; without one (a device, or no dashboard) the first page is home. */
export const load: PageLoad = async ({ params, parent }) => {
	const { pages } = await parent();
	const current = pages.find((p) => p.path === `/${params.page ?? ''}`);
	if (!current) {
		const home = pages.find((p) => !p.hidden);
		if (params.page || !home) error(404, 'Not found');
		redirect(307, `#${home.path}`);
	}
	// Below the page: one of its tabs, then an address of a widget (`paths`); either may be left out.
	const [first, ...rest] = params.path.split('/');
	const named = current.tabs.find((t) => t.slug === first);
	const tab = named ?? current.tabs[0];
	const path = named ? rest.join('/') : params.path;
	const widgets = tab.widgets.map((w) => ({ widget: w, path: pathProps(w, path) }));
	if (path && !widgets.some((w) => w.path)) error(404, 'Not found');
	return { current, tab, widgets };
};
