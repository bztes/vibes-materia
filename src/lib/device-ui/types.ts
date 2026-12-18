import type { Capability } from '#sdk/types.ts';
import type { Component } from 'svelte';

export interface ShellPage {
	id: string;
	title: string;
	path: string;
	/** Listed last in the page list, below the other pages. */
	menu?: boolean;
	/** Not listed: reached by links only. */
	hidden?: boolean;
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	icon?: Component<any>;
}

export interface ShellWidget {
	page: string;
	title: string;
	wide?: boolean;
	/** Tab (subpage) of its page (default `General`); a page with one tab has no subpages. */
	tab?: string;
	/** Full width, no card and title. */
	plain?: boolean;
	/** `account`: every account sees it; else those with the capability (default `admin`). */
	access?: 'account' | Capability;
	props: Record<string, unknown>;
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	component: Component<any>;
}

export interface ShellProps {
	device: { name: string; kind: 'hub' | 'device' };
	pages: ShellPage[];
	widgets: ShellWidget[];
	/** Skip the login check (previews). */
	preview?: boolean;
}
