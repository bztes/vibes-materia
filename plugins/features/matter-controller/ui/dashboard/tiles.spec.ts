import { describe, expect, it } from 'vitest';
import { DEVICE_TYPE } from '#sdk/matter';
import { CLUSTER, type Endpoint, type Node } from '../matter';
import { bulbColor, tile } from './tiles';

const ep = (id: number, deviceTypes: number[], clusters: number[], state: Partial<Endpoint> = {}) =>
	({ id, deviceTypes, clusters, ...state }) as Endpoint;
const node = (...endpoints: Endpoint[]) =>
	({ id: 1, name: 'Device', state: 'online', online: true, endpoints }) as Node;
const yes = () => true;

const light = (state: Partial<Endpoint>) =>
	ep(
		1,
		[DEVICE_TYPE.dimmableLight],
		[CLUSTER.onOff, CLUSTER.levelControl, CLUSTER.colorControl],
		state
	);
const outlet = (id: number, on: boolean) =>
	ep(id, [DEVICE_TYPE.onOffPlugInUnit], [CLUSTER.onOff], { on });

describe('tile', () => {
	it('shows a light that is on in its colour, its brightness as the bar', () => {
		const t = tile(node(light({ on: true, level: 127, colorTemperature: 370 })), yes)!;
		expect(t).toMatchObject({ size: 's', tone: 'light', status: '50 %', bar: 50 });
		expect(t.color).toMatch(/^oklch/);
		expect(t.toggle?.id).toBe(1);
	});

	it('greys out a light that is off, without a bar', () => {
		const t = tile(node(light({ on: false, level: 127 })), yes)!;
		expect(t).toMatchObject({ tone: 'off', status: 'Off', bar: undefined });
	});

	it('gives no icon switch to an account that may only view the device', () => {
		expect(tile(node(light({ on: true })), () => false)!.toggle).toBeUndefined();
	});

	it('shows a fan with a light wide, one part each, no icon switch, its power once', () => {
		const fan = ep(1, [DEVICE_TYPE.fan], [CLUSTER.onOff, CLUSTER.fanControl], {
			on: false,
			power: 0
		});
		const lamp = ep(2, [DEVICE_TYPE.onOffLight], [CLUSTER.onOff], { on: true, power: 8 });
		const meter = ep(3, [DEVICE_TYPE.electricalSensor], [CLUSTER.electricalPowerMeasurement], {
			power: 9
		});
		const t = tile(node(fan, lamp, meter), yes)!;
		expect(t).toMatchObject({ size: 'm', tone: 'active', status: '1 of 2 on · 9 W' });
		expect(t.parts?.map((p) => p.on)).toEqual([false, true]);
		expect(t.toggle).toBeUndefined();
		expect(tile(node(fan, lamp), yes)).toMatchObject({ status: '1 of 2 on · 8 W' });
	});

	it('shows the power of a socket with a meter on its own endpoint like one in it', () => {
		const meter = ep(
			7,
			[DEVICE_TYPE.electricalSensor],
			[CLUSTER.electricalPowerMeasurement, CLUSTER.electricalEnergyMeasurement],
			{ power: 45.2, energy: 12.3 }
		);
		expect(tile(node(outlet(1, true), meter), yes)).toMatchObject({
			size: 's',
			status: 'On · 45 W',
			toggle: { id: 1 }
		});
		expect(tile(node(outlet(1, false), meter), yes)).toMatchObject({ status: 'Off' });
	});

	it('keeps a climate sensor small, with its readings as the status', () => {
		const t = tile(
			node(
				ep(1, [DEVICE_TYPE.temperatureSensor], [CLUSTER.temperatureMeasurement], {
					temperature: 21.43
				}),
				ep(2, [DEVICE_TYPE.humiditySensor], [CLUSTER.relativeHumidityMeasurement], {
					humidity: 48
				})
			),
			yes
		)!;
		expect(t).toMatchObject({ size: 's', tone: 'on', status: '21.4 °C · 48 %' });
	});

	it('flags a leak as an alarm and an unlocked door as a warning', () => {
		const leak = ep(1, [DEVICE_TYPE.waterLeakDetector], [CLUSTER.booleanState], {
			stateValue: true
		});
		expect(tile(node(leak), yes)).toMatchObject({ tone: 'alarm', status: 'Leak' });
		const lock = ep(1, [DEVICE_TYPE.doorLock], [CLUSTER.doorLock], { lockState: 2 });
		expect(tile(node(lock), yes)).toMatchObject({ tone: 'warn', status: 'Unlocked' });
	});

	it('shows a heating thermostat wide, the room temperature large', () => {
		const t = tile(
			node(
				ep(1, [DEVICE_TYPE.thermostat], [CLUSTER.thermostat], {
					systemMode: 4,
					localTemperature: 20.8,
					heatingSetpoint: 21.5
				})
			),
			yes
		)!;
		expect(t).toMatchObject({
			size: 'm',
			tone: 'heat',
			big: '20.8 °C',
			status: 'Heating to 21.5 °C'
		});
	});

	it('shows an offline device as such, whatever its last state', () => {
		const n = { ...node(light({ on: true })), state: 'offline' as const };
		expect(tile(n, yes)).toMatchObject({ tone: 'offline', status: 'Offline' });
	});
});

describe('bulbColor', () => {
	it('is amber when warm and blue when cool', () => {
		expect(bulbColor(light({ colorTemperature: 454 }))).toMatch(/ 75\)$/);
		expect(bulbColor(light({ colorTemperature: 154 }))).toMatch(/ 240\)$/);
	});
});
