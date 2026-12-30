/**
 * What the hub reports about paired devices (`GET /api/v1/controller/nodes`) and the Matter
 * commands/writes the dashboard sends. Cluster and device type IDs come from `#sdk/matter`.
 */
import { api } from '#sdk/device-ui';
import type { Level, Owned, Share } from './access';
import { CLUSTER, DEVICE_TYPE, deviceTypeName, isUtility } from '#sdk/matter';

export { CLUSTER };

export interface Endpoint {
	id: number;
	/** Its own name and tags, e.g. of one socket of a power strip; missing: the device's apply. */
	name?: string;
	tags?: string[];
	/** What the account may do with it; missing: everything. */
	access?: Level;
	/** Its own shares, with full access to its device. */
	share?: Share;
	/** What the endpoint is. */
	deviceTypes: number[];
	/** What it can do: its server clusters. Missing from hubs with older firmware. */
	clusters?: number[];
	/** Clusters it uses as a client: what it can be linked to others for. */
	clientClusters?: number[];
	on?: boolean | null;
	/** 1–254. */
	level?: number | null;
	/** Color Control ColorTemperatureMireds (1,000,000 / K); missing without tunable white. */
	colorTemperature?: number | null;
	/** Coolest (min mireds) and warmest (max mireds) the light can do. */
	colorTempMin?: number | null;
	colorTempMax?: number | null;
	/** Window covering, 0 (open) – 100 (closed). */
	closedPercent?: number | null;
	/** 0 not fully locked, 1 locked, 2 unlocked, 3 unlatched. */
	lockState?: number | null;
	localTemperature?: number | null;
	/** Thermostat OutdoorTemperature (optional attribute), °C. */
	outdoorTemperature?: number | null;
	/** Thermostat SystemMode: 0 off, 1 auto, 3 cool, 4 heat, 7 fan, 8 dry … */
	systemMode?: number | null;
	heatingSetpoint?: number | null;
	coolingSetpoint?: number | null;
	controlSequence?: number | null;
	/** FanControl FanMode: 0 off, 1 low, 2 medium, 3 high, 5 auto. */
	fanMode?: number | null;
	temperature?: number | null;
	humidity?: number | null;
	/** BooleanState, e.g. contact sensor: true = closed. */
	stateValue?: boolean | null;
	occupied?: boolean | null;
	/** lx. */
	illuminance?: number | null;
	/** hPa. */
	pressure?: number | null;
	/** Electrical Power Measurement ActivePower, W. */
	power?: number | null;
	/** Electrical Energy Measurement CumulativeEnergyImported, kWh. */
	energy?: number | null;
	/** … CumulativeEnergyExported, kWh: only meters that tell what is fed in. */
	energyExported?: number | null;
	/** Of a meter: the endpoints it measures (Power Topology); missing: the whole device. */
	measures?: number[];
	/** Generic Switch FeatureMap: 0x10 multi-press (double press), 0x20 action switch. */
	switchFeatures?: number | null;
}

/** `access`: for the device (its endpoints may have their own); `share`: with full access. */
export interface Node extends Owned {
	id: number;
	name: string;
	state: 'connecting' | 'online' | 'offline';
	online: boolean;
	/** Read every minute while online, if the device has the diagnostics clusters. */
	diagnostics?: {
		/** s */
		uptime?: number;
		rebootCount?: number;
		/** Bytes. */
		heapFree?: number;
		heapHighWatermark?: number;
	};
	/** Set by admins; the dashboard can group by them. Missing from older firmware. */
	tags?: string[];
	vendor?: string;
	product?: string;
	softwareVersion?: string;
	/** Devices that take Matter updates: read every minute while online. */
	update?: {
		state?:
			| 'unknown'
			| 'idle'
			| 'querying'
			| 'delayedOnQuery'
			| 'downloading'
			| 'applying'
			| 'delayedOnApply'
			| 'rollingBack'
			| 'delayedOnUserConsent';
		/** %, while downloading. */
		progress?: number;
		/** The version waiting for approval (updates on approval). */
		available?: string;
	};
	/** Battery-powered devices: %, and/or the coarse level. */
	battery?: number;
	batteryLevel?: 'ok' | 'warning' | 'critical';
	/** s since the device last reported anything; missing: not since the hub started. */
	lastSeenAgo?: number;
	/** Unix time of that, once the hub's clock is set. */
	lastSeen?: number;
	endpoints: Endpoint[];
}

/** "just now", "5 min ago", "3 h ago", "2 days ago". */
/** How a device's battery stands: `err` near empty, `warn` low. */
export const batteryTone = (n: Node) =>
	n.batteryLevel === 'critical' || (n.battery != null && n.battery <= 10)
		? 'err'
		: n.batteryLevel === 'warning' || (n.battery != null && n.battery <= 25)
			? 'warn'
			: 'neutral';

export function ago(seconds: number): string {
	if (seconds < 60) return 'just now';
	if (seconds < 3600) return `${Math.floor(seconds / 60)} min ago`;
	if (seconds < 86400) return `${Math.floor(seconds / 3600)} h ago`;
	const d = Math.floor(seconds / 86400);
	return `${d} day${d === 1 ? '' : 's'} ago`;
}

/** Longest tag of a device or an automation (the hub's `ESPM_MAX_TAG_LEN`). */
export const MAX_TAG_LEN = 24;

/** All tags of the given devices or automations, sorted. */
export const allTags = (items: { tags?: string[] }[]) =>
	[...new Set(items.flatMap((n) => n.tags ?? []))].sort((a, b) => a.localeCompare(b));

/** All tags in use on devices and their parts, to suggest. */
export const deviceTags = (nodes: Node[]) =>
	allTags([...nodes, ...nodes.flatMap((n) => n.endpoints)]);

/** Rename a device or its parts and/or replace their tags (edit access), share it (full access). */
export function updateNode(
	id: number,
	changes: {
		name?: string;
		tags?: string[];
		owner?: number;
		share?: Share;
		/** Per endpoint: its own name and tags, empty for the device's. */
		parts?: Record<number, { name: string; tags: string[] }>;
		/** Per endpoint: its own shares. */
		endpoints?: Record<number, Share>;
	}
) {
	return api(`/api/v1/controller/nodes/${id}`, { method: 'PUT', body: changes });
}

/** Send a cluster command; `data` in esp-matter's format, e.g. `{"0:U8": 4}`. */
export function invoke(
	node: number,
	endpoint: number,
	cluster: number,
	command: number,
	data?: Record<string, number>,
	timedMs?: number
) {
	return api('/api/v1/controller/invoke', {
		body: { node, endpoint, cluster, command, data, timedMs }
	});
}

/** Write an attribute; `type` is the TLV type, e.g. `U8` or `I16`. */
export function write(
	node: number,
	endpoint: number,
	cluster: number,
	attribute: number,
	type: string,
	value: number | boolean
) {
	return api('/api/v1/controller/write', {
		body: { node, endpoint, cluster, attribute, type, value }
	});
}

export const typeName = (ep: Endpoint) =>
	ep.deviceTypes
		.filter((t) => !isUtility(t))
		.map(deviceTypeName)
		.join(', ');

export const is = (ep: Endpoint, type: number) => ep.deviceTypes.includes(type);

/** For hubs that don't report `clusters` yet: the clusters behind the reported attributes. */
const ATTRIBUTE_CLUSTERS: [keyof Endpoint, number][] = [
	['on', CLUSTER.onOff],
	['level', CLUSTER.levelControl],
	['colorTemperature', CLUSTER.colorControl],
	['closedPercent', CLUSTER.windowCovering],
	['lockState', CLUSTER.doorLock],
	['localTemperature', CLUSTER.thermostat],
	['outdoorTemperature', CLUSTER.thermostat],
	['systemMode', CLUSTER.thermostat],
	['heatingSetpoint', CLUSTER.thermostat],
	['coolingSetpoint', CLUSTER.thermostat],
	['fanMode', CLUSTER.fanControl],
	['temperature', CLUSTER.temperatureMeasurement],
	['humidity', CLUSTER.relativeHumidityMeasurement],
	['stateValue', CLUSTER.booleanState],
	['occupied', CLUSTER.occupancySensing],
	['illuminance', CLUSTER.illuminanceMeasurement],
	['pressure', CLUSTER.pressureMeasurement],
	['power', CLUSTER.electricalPowerMeasurement],
	['energy', CLUSTER.electricalEnergyMeasurement],
	['energyExported', CLUSTER.electricalEnergyMeasurement]
];

/** The server clusters of an endpoint. */
export const clustersOf = (ep: Endpoint): number[] =>
	ep.clusters ?? [...new Set(ATTRIBUTE_CLUSTERS.filter(([key]) => key in ep).map(([, c]) => c))];

export const hasCluster = (ep: Endpoint, cluster: number) => clustersOf(ep).includes(cluster);

/** Thermostat SystemMode values. */
export const SYSTEM_MODES: Record<number, string> = {
	0: 'Off',
	1: 'Auto',
	3: 'Cool',
	4: 'Heat',
	5: 'Emergency heat',
	6: 'Precooling',
	7: 'Fan',
	8: 'Dry',
	9: 'Sleep'
};

/** The modes a thermostat endpoint offers, from its ControlSequenceOfOperation. */
export function systemModes(ep: Endpoint): number[] {
	if (is(ep, DEVICE_TYPE.roomAirConditioner)) return [1, 3, 4, 8, 7]; // room air conditioner
	const seq = ep.controlSequence ?? 4;
	const cool = [0, 1, 4, 5].includes(seq);
	const heat = [2, 3, 4, 5].includes(seq);
	return [...(cool && heat ? [1] : []), ...(cool ? [3] : []), ...(heat ? [4] : [])];
}

export const FAN_MODES = [
	{ value: '0', label: 'Off' },
	{ value: '1', label: 'Low' },
	{ value: '2', label: 'Medium' },
	{ value: '3', label: 'High' },
	{ value: '5', label: 'Auto' }
];
