import { describe, expect, it } from 'vitest';
import { DEVICE_TYPE } from '#sdk/matter';
import { CLUSTER, type Endpoint, type Node } from './matter';
import { cardsOf, endpointLabel } from './parts';

const ep = (id: number, deviceTypes: number[], clusters: number[], state: Partial<Endpoint> = {}) =>
	({ id, deviceTypes, clusters, ...state }) as Endpoint;
const outlet = (id: number, state: Partial<Endpoint> = {}) =>
	ep(id, [DEVICE_TYPE.onOffPlugInUnit], [CLUSTER.onOff], { on: true, ...state });
const meter = (id: number, measures?: number[]) =>
	ep(id, [DEVICE_TYPE.electricalSensor], [CLUSTER.electricalPowerMeasurement], {
		power: 10 * id,
		measures
	});
const strip = (...endpoints: Endpoint[]) =>
	({ id: 7, name: 'Desk strip', tags: ['Office'], state: 'online', endpoints }) as Node;

/** Per card: key, name, tags and endpoints. */
const shown = (node: Node) =>
	cardsOf(node).map((c) => [c.key, c.node.name, c.node.tags, c.node.endpoints.map((e) => e.id)]);

describe('cardsOf', () => {
	it('gives every socket a card, with its own name and tags or the device’s', () => {
		const node = strip(outlet(1, { name: 'Coffee machine', tags: ['Kitchen'] }), outlet(2));
		expect(shown(node)).toEqual([
			['7:1', 'Coffee machine', ['Kitchen'], [1]],
			['7:2', 'Desk strip 2', ['Office'], [2]]
		]);
	});

	it('puts a meter with the one socket it measures, one of several on a card of the device', () => {
		const node = strip(outlet(1), outlet(2), meter(3, [1]), meter(4, [4, 2]), meter(5, [1, 2]));
		expect(shown(node)).toEqual([
			['7:1', 'Desk strip 1', ['Office'], [1, 3]],
			['7:2', 'Desk strip 2', ['Office'], [2, 4]],
			['7', 'Desk strip', ['Office'], [5]]
		]);
		expect(shown(strip(outlet(1), outlet(2), meter(3)))[2]).toEqual([
			'7',
			'Desk strip',
			['Office'],
			[3]
		]);
	});

	it('keeps a device of different things, of sensors or with one socket on one card', () => {
		const fan = ep(1, [DEVICE_TYPE.fan], [CLUSTER.fanControl]);
		const light = ep(2, [DEVICE_TYPE.dimmableLight], [CLUSTER.onOff, CLUSTER.levelControl]);
		expect(shown(strip(fan, light))).toEqual([['7', 'Desk strip', ['Office'], [1, 2]]]);
		const temperature = (id: number) =>
			ep(id, [DEVICE_TYPE.temperatureSensor], [CLUSTER.temperatureMeasurement]);
		expect(cardsOf(strip(temperature(1), temperature(2)))).toHaveLength(1);
		expect(shown(strip(outlet(1), meter(2)))).toEqual([['7', 'Desk strip', ['Office'], [1, 2]]]);
	});

	it('names the card after the socket when the account may see just that one', () => {
		expect(shown(strip(outlet(2, { name: 'TV', tags: ['Living room'] })))).toEqual([
			['7', 'TV', ['Living room'], [2]]
		]);
	});
});

describe('endpointLabel', () => {
	it('names parts and their meters, and numbers other endpoints', () => {
		const node = strip(outlet(1, { name: 'TV' }), outlet(2), meter(3, [1]), meter(4));
		expect(node.endpoints.map((e) => endpointLabel(node, e, true))).toEqual([
			'TV',
			'Desk strip 2',
			'TV · meter',
			'Desk strip · endpoint 4'
		]);
		expect(endpointLabel(strip(outlet(1)), outlet(1), false)).toBe('Desk strip');
	});
});
