import { api } from '#sdk/device-ui';
import type { Scene } from '../automations';
import type { Node } from '../matter';
import { partTags } from '../parts';

/** Activate a scene: how many endpoints were skipped (no access). */
export async function runScene(id: number) {
	const res = await api<{ skipped: number }>(`/api/v1/controller/scenes/${id}/activate`, {
		method: 'POST'
	});
	return res.skipped ?? 0;
}

/**
 * The tags all devices (or parts, with their own) of a scene share: the dashboard groups it shows in. None when a device of
 * it isn't in `nodes` (not shared with the account) or it has no devices.
 */
export function sceneTags(scene: Scene, nodes: Node[]): string[] {
	const lists = scene.members.map((m) => {
		const node = nodes.find((n) => n.id === m.node);
		const ep = node?.endpoints.find((e) => e.id === m.endpoint);
		return node ? partTags(node, ep) : [];
	});
	if (!lists.length) return [];
	return lists[0].filter((t) => lists.every((l) => l.includes(t)));
}
