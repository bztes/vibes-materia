import { describe, expect, it } from 'vitest';
import type { Scene } from '../automations';
import type { Node } from '../matter';
import { sceneTags } from './scenes';

const node = (id: number, tags?: string[]) => ({ id, tags }) as Node;
const scene = (...nodes: number[]) =>
	({ members: nodes.map((n) => ({ node: n, endpoint: 1, on: true })) }) as Scene;

describe('sceneTags', () => {
	const nodes = [
		node(1, ['Bedroom', 'Lights']),
		node(2, ['Bedroom']),
		node(3, ['Kitchen']),
		node(4)
	];

	it('gives the tags all its devices share', () => {
		expect(sceneTags(scene(1), nodes)).toEqual(['Bedroom', 'Lights']);
		expect(sceneTags(scene(1, 2), nodes)).toEqual(['Bedroom']);
		expect(sceneTags(scene(1, 1), nodes)).toEqual(['Bedroom', 'Lights']);
	});

	it('gives none across rooms, with untagged or unknown devices, or without devices', () => {
		expect(sceneTags(scene(1, 3), nodes)).toEqual([]);
		expect(sceneTags(scene(1, 4), nodes)).toEqual([]);
		expect(sceneTags(scene(1, 9), nodes)).toEqual([]);
		expect(sceneTags(scene(), nodes)).toEqual([]);
	});
});
