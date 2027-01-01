/**
 * The pages and widgets of the device. These are the previews' (`pnpm dev:ui`): every widget with
 * its first story, the device API mocked (lib/preview). A firmware build writes its own file
 * with the same exports (src/lib/server/builds/device-ui.ts).
 */
import ChartLine from '@lucide/svelte/icons/chart-line';
import Component from '@lucide/svelte/icons/component';
import LayoutDashboard from '@lucide/svelte/icons/layout-dashboard';
import SettingsIcon from '@lucide/svelte/icons/settings';
import Workflow from '@lucide/svelte/icons/workflow';
import { mount } from 'svelte';
import { browser } from '$app/env';
import { registerCapabilities, registerSpotItems, registerValueTargets } from '#sdk/device-ui';
import {
	capabilityStories,
	mockDevice,
	spotStories,
	valueTargetStories,
	widgetStories
} from './lib/preview/stories';
import StoryList from './lib/preview/StoryList.svelte';
import StoryMenu from './lib/preview/StoryMenu.svelte';
import type { Device, DevicePage, Widget } from './lib/types';

mockDevice();
if (browser) mount(StoryMenu, { target: document.body });
registerCapabilities(capabilityStories);
registerSpotItems(spotStories);
registerValueTargets(valueTargetStories.map((s) => s.target));

export const device: Device = { name: 'Living room hub', kind: 'hub' };

/** The first story of every widget on each of its tabs (one widget may serve several, with other props). */
const widgetsOn = (page: string): Widget[] =>
	widgetStories
		.filter(
			(s, i) => widgetStories.findIndex((o) => o.component === s.component && o.tab === s.tab) === i
		)
		.filter((s) => (s.page ?? 'dashboard') === page)
		.map((s) => ({ ...s, title: s.name, props: s.props ?? {} }));

const devicePages: Omit<DevicePage, 'widgets'>[] = [
	{ id: 'dashboard', title: 'Dashboard', path: '/', icon: LayoutDashboard },
	{ id: 'automations', title: 'Automations', path: '/automations', icon: Workflow },
	{ id: 'history', title: 'History', path: '/history', icon: ChartLine, hidden: true },
	{ id: 'settings', title: 'Admin', path: '/admin', icon: SettingsIcon, menu: true }
];

export const pages: DevicePage[] = [
	...devicePages.map((page) => ({ ...page, widgets: widgetsOn(page.id) })),
	{
		id: 'components',
		title: 'Components',
		path: '/components',
		icon: Component,
		menu: true,
		widgets: [
			{ title: 'Components', plain: true, props: {}, paths: ['[...key]'], component: StoryList }
		]
	}
];
