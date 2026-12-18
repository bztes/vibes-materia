/**
 * What the automation widgets show, polled from the hub: the automations, and the devices and
 * scenes they can use (`lists`).
 */
import { Poll } from '#sdk/device-ui';
import { CLUSTER, type Node } from '../matter';
import { sensors } from './watches';
import { controllables, endpointsWith, type Clock, type Rule, type Scene } from '../automations';
import type { Lists } from './describe';

export class AutomationData {
	readonly rules = new Poll<{ rules: Rule[]; clock: Clock; max: number }>(
		'/api/v1/controller/automations',
		30000
	);
	readonly nodes = new Poll<{ nodes: Node[] }>('/api/v1/controller/nodes', 30000);
	readonly scenes = new Poll<{ scenes: Scene[] }>('/api/v1/controller/scenes', 30000);

	readonly lists: Lists = $derived(
		listsOf(this.nodes.current?.nodes ?? [], this.scenes.current?.scenes ?? [])
	);
}

/** What automations can use: buttons and sensors to start them, devices and scenes to control. */
export function listsOf(nodes: Node[], scenes: Scene[]): Lists {
	return {
		buttons: endpointsWith(nodes, CLUSTER.switch, 'button'),
		targets: controllables(nodes),
		sensors: sensors(nodes),
		scenes
	};
}
