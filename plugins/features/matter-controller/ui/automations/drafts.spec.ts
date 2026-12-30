import { describe, expect, it } from 'vitest';
import { toAction, type Action } from '../automations';
import { CLUSTER, type Endpoint, type Node } from '../matter';
import type { Lists } from './describe';
import { draftOf, isEmpty, resolve } from './drafts';

const ep = { id: 1, clusters: [CLUSTER.onOff, CLUSTER.levelControl], on: true } as Endpoint;
const node = { id: 5, name: 'Lamp', online: true, endpoints: [ep] } as Node;
const lists: Lists = {
	buttons: [],
	targets: [{ key: '5:1', label: 'Lamp', node, ep }],
	sensors: [],
	scenes: []
};
const none: Lists = { ...lists, targets: [] };

describe('saved actions', () => {
	const custom: Action = { type: 'invoke', node: 5, endpoint: 1, cluster: 6, command: 64 };

	it('keeps a custom command and shows none of the offered ones as picked', () => {
		const r = resolve(draftOf(custom, lists), lists, false);
		expect(r.action).toEqual(custom);
		expect(r.command).toBe('');
	});

	it('keeps the action of a device the account may not control', () => {
		const off = toAction(5, 1, 'off');
		expect(resolve(draftOf(off, none), none, false).action).toEqual(off);
	});

	it('takes another command once picked', () => {
		const d = { ...draftOf(custom, lists), saved: undefined, picked: 'off' };
		expect(resolve(d, lists, false).action).toEqual(toAction(5, 1, 'off'));
	});

	it('drops a "while held" command when the trigger is no longer a held button', () => {
		const dim: Action = { type: 'endpoint', node: 5, endpoint: 1, command: 'dim_up' };
		const d = draftOf(dim, lists);
		expect(resolve(d, lists, true).action).toEqual(dim);
		expect(resolve(d, lists, false).action).toEqual(toAction(5, 1, 'on'));
	});
});

it('a new action is empty and not ready', () => {
	const d = draftOf(undefined, lists);
	expect(isEmpty(d)).toBe(true);
	expect(resolve(d, lists, false).action).toBeUndefined();
	expect(isEmpty({ ...d, target: '5:1' })).toBe(false);
});
