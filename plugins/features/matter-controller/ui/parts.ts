/**
 * Devices that are several things in one housing – the sockets of a power strip, the channels of a
 * relay: each of these parts has its own card on the dashboard, and may have its own name and tags.
 */
import { deviceKind, splitEndpoints, visibleEndpoints } from './clusters';
import { typeName, type Endpoint, type Node } from './matter';
import type { ShareEndpoint } from './sharing/SharePanel.svelte';

/** Those of a device's endpoints with controls that are its parts, see `partsOf`. */
const partsAmong = (ctrl: Endpoint[]) =>
	new Set(ctrl.map(deviceKind)).size < ctrl.length ? ctrl : [];

/**
 * The parts of a device: its endpoints with controls, if two of them are the same kind of thing.
 * None for a device that is one thing, like a fan with a light.
 */
export const partsOf = (node: Node): Endpoint[] => partsAmong(splitEndpoints(node).ctrl);

/** A part without a name of its own: "Desk strip 2". */
export const defaultPartName = (device: string, index: number) => `${device} ${index + 1}`;

/** An endpoint's own name, else a part's number; `undefined` for one that is just the device. */
function partName(node: Node, ep: Endpoint, parts = partsOf(node)): string | undefined {
	if (ep.name) return ep.name;
	const i = parts.findIndex((p) => p.id === ep.id);
	return i < 0 ? undefined : defaultPartName(node.name, i);
}

/** An endpoint's own tags, else its device's. */
export const partTags = (node: Node, ep?: Endpoint): string[] =>
	ep?.tags?.length ? ep.tags : (node.tags ?? []);

/** The endpoint a meter on an endpoint of its own measures, if it is just one. */
function measuredBy(node: Node, meter: Endpoint): Endpoint | undefined {
	const ids = (meter.measures ?? []).filter((id) => id !== meter.id);
	return ids.length === 1 ? node.endpoints.find((ep) => ep.id === ids[0]) : undefined;
}

/** An endpoint in a list to pick from; `several`: the device has more than one in it. */
export function endpointLabel(node: Node, ep: Endpoint, several: boolean, word = 'endpoint') {
	const parts = partsOf(node);
	const name = partName(node, ep, parts);
	if (name) return name;
	const measured = measuredBy(node, ep);
	if (measured) return `${partName(node, measured, parts) ?? node.name} · meter`;
	return several ? `${node.name} · ${word} ${ep.id}` : node.name;
}

/** An endpoint across all devices, as a key for lists. */
export const endpointKey = (node: number, endpoint: number) => `${node}:${endpoint}`;

/** An endpoint to pick, named by `endpointLabel`. */
export interface Choice {
	key: string;
	node: Node;
	ep: Endpoint;
	label: string;
}

/** The endpoints of all devices that `pick` takes, to pick from. */
export function choices(nodes: Node[], pick: (ep: Endpoint) => boolean, word?: string): Choice[] {
	return nodes.flatMap((node) => {
		const eps = node.endpoints.filter(pick);
		return eps.map((ep) => ({
			key: endpointKey(node.id, ep.id),
			node,
			ep,
			label: endpointLabel(node, ep, eps.length > 1, word)
		}));
	});
}

/** A card of the dashboard: a device, or one part of it. */
export interface Card {
	key: string;
	/** What the card shows: the device with only the card's endpoints, name and tags. */
	node: Node;
	device: Node;
	/** The part's endpoint; missing: the device, or what of it belongs to no part. */
	part?: number;
}

export function cardsOf(device: Node): Card[] {
	const { ctrl, sensors } = splitEndpoints(device);
	const parts = partsAmong(ctrl);
	const key = String(device.id);
	const as = (ep: Endpoint, endpoints: Endpoint[]): Node => ({
		...device,
		name: partName(device, ep, parts) ?? device.name,
		tags: partTags(device, ep),
		endpoints
	});
	if (!parts.length) {
		// Of a strip an account may see just one socket of: that socket's name and tags.
		const node = ctrl.length === 1 ? as(ctrl[0], device.endpoints) : device;
		return [{ key, node, device }];
	}
	/** Per part: its endpoint and those of the meters that measure just it. */
	const own = new Map(parts.map((ep) => [ep.id, [ep]]));
	const rest: Endpoint[] = [];
	for (const s of sensors) {
		const measured = measuredBy(device, s);
		((measured && own.get(measured.id)) ?? rest).push(s);
	}
	const cards: Card[] = parts.map((ep) => ({
		key: endpointKey(device.id, ep.id),
		node: as(ep, own.get(ep.id)!),
		device,
		part: ep.id
	}));
	if (rest.length) cards.push({ key, node: { ...device, endpoints: rest }, device });
	return cards;
}

/** A device's endpoints for its Sharing tab, each shared on its own; none when it has just one. */
export function shareEndpoints(node: Node): ShareEndpoint[] | undefined {
	const eps = visibleEndpoints(node);
	if (eps.length < 2) return undefined;
	const parts = partsOf(node).length > 0;
	return eps.map((ep) => ({
		id: ep.id,
		label: parts ? endpointLabel(node, ep, true) : `${typeName(ep) || 'Part'} · ${ep.id}`,
		share: ep.share ?? {}
	}));
}
