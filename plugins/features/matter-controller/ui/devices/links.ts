/** Links between devices (`/api/v1/controller/links`): Bindings the hub sets up. */
import { api } from '#sdk/device-ui';
import { clusterName } from '#sdk/matter';
import { CLUSTER, hasCluster, type Endpoint, type Node } from '../matter';
import { choices } from '../parts';

export interface Link {
	cluster: number;
	node: number;
	endpoint: number;
}

export interface LinkState {
	state: 'idle' | 'busy';
	error?: string;
	/** Missing: not read yet. */
	links?: Link[];
}

/** `read`: read them from the device again, not what the hub remembers. */
export const getLinks = (node: number, endpoint: number, read = false) =>
	api<LinkState>(
		`/api/v1/controller/links?node=${node}&endpoint=${endpoint}${read ? '&read=1' : ''}`
	);

export const setLinks = (node: number, endpoint: number, cluster: number, targets: Target[]) =>
	api<LinkState>('/api/v1/controller/links', {
		method: 'PUT',
		body: {
			node,
			endpoint,
			cluster,
			targets: targets.map((t) => ({ node: t.node, endpoint: t.endpoint }))
		}
	});

/** Links a device follows one of: a sensor is read, not combined. */
const SINGLE: number[] = [
	CLUSTER.temperatureMeasurement,
	CLUSTER.relativeHumidityMeasurement,
	CLUSTER.pressureMeasurement,
	CLUSTER.illuminanceMeasurement,
	CLUSTER.occupancySensing,
	CLUSTER.booleanState
];

/** What a link of the cluster does, from the linked device's view. */
const VERBS: Partial<Record<number, string>> = {
	[CLUSTER.onOff]: 'Switches',
	[CLUSTER.levelControl]: 'Dims',
	[CLUSTER.colorControl]: 'Sets the color of',
	[CLUSTER.windowCovering]: 'Moves',
	[CLUSTER.thermostat]: 'Controls',
	[CLUSTER.temperatureMeasurement]: 'Room temperature from',
	[CLUSTER.relativeHumidityMeasurement]: 'Humidity from',
	[CLUSTER.occupancySensing]: 'Occupancy from'
};

export interface Target {
	/** Its `endpointKey`. */
	key: string;
	node: number;
	endpoint: number;
	label: string;
}

export interface LinkGroup {
	key: string;
	endpoint: number;
	cluster: number;
	label: string;
	single: boolean;
	/** Endpoints of other devices serving the cluster. */
	targets: Target[];
}

/** The clusters an endpoint can be linked for, with what it can be linked to. */
export function linkGroups(node: Node, ep: Endpoint, nodes: Node[], several: boolean): LinkGroup[] {
	return (ep.clientClusters ?? []).flatMap((cluster) => {
		if (!(cluster in VERBS) && !SINGLE.includes(cluster)) return [];
		const targets = choices(
			nodes.filter((n) => n.id !== node.id),
			(e) => hasCluster(e, cluster)
		).map((c) => ({ key: c.key, node: c.node.id, endpoint: c.ep.id, label: c.label }));
		if (!targets.length) return [];
		const verb = VERBS[cluster] ?? clusterName(cluster);
		return [
			{
				key: `${ep.id}:${cluster}`,
				endpoint: ep.id,
				cluster,
				label: several ? `Endpoint ${ep.id} · ${verb}` : verb,
				single: SINGLE.includes(cluster),
				targets
			}
		];
	});
}
