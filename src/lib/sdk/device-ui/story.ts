import type { Component } from 'svelte';
import type { UiWidget } from '../types';
import type { SpotItem } from './spots.svelte';
import type { ValueTarget } from './values.svelte';

/**
 * A widget preview (`pnpm dev:ui`): `stories.ts` in a plugin folder exports `Story[]` as
 * default (also on the previews' pages, placed there as a widget is; page `dashboard` by default)
 * and as `parts` (components inside widgets, e.g. a dialog's content). The
 * device API is mocked from `api`: keys are `GET /path` (or just `/path`) and `POST /path`; an
 * answer may be a function of the request URL.
 */
export interface Story extends Partial<
	Pick<UiWidget, 'page' | 'tab' | 'wide' | 'plain' | 'paths'>
> {
	name: string;
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	component: Component<any>;
	props?: Record<string, unknown>;
	api?: Record<string, unknown>;
}

/** A spot item on every preview (`export const spotStories` of a `stories.ts`), with its mocked API. */
export interface SpotStory extends SpotItem {
	api?: Record<string, unknown>;
}

/** A value target on every preview (`export const valueTargetStories` of a `stories.ts`), with its mocked API. */
export interface ValueTargetStory {
	target: ValueTarget;
	api?: Record<string, unknown>;
}
