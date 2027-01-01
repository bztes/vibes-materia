import type { Component } from 'svelte';
import type { UiPage, UiWidget } from '#sdk/types.ts';

/** What `device.ts` says about the device. */
export interface Device {
	/** The firmware's; the device tells its own (one firmware, many devices). */
	name: string;
	/** Hubs have accounts: each sees the widgets of its capabilities, and the devices it has grants for. */
	kind: 'hub' | 'device';
}

export interface Widget extends Omit<UiWidget, 'page' | 'file' | 'order' | 'props'> {
	props: Record<string, unknown>;
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	component: Component<any>;
}

export interface DevicePage extends Omit<UiPage, 'icon' | 'order'> {
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	icon?: Component<any>;
	widgets: Widget[];
}

/** A page as an account sees it. */
export interface VisiblePage extends Omit<DevicePage, 'widgets'> {
	tabs: { title: string; slug: string; widgets: Widget[] }[];
}
