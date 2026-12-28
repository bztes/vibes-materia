import {
	CLUSTER,
	DEVICE_TYPE,
	cString,
	definePeripheral,
	type Contributor,
	type Settings
} from '#sdk';

/** How a meter is read: the hardware between it and the ESP32. */
type Source = 'pulse' | 'ir' | 'p1' | 'mbus' | 'tic';

const sourceOf = (s: Settings) => s.source as Source;
const pulses = (s: Settings) => s.source === 'pulse';
const serial = (s: Settings) => s.source !== 'pulse';
/** Interfaces that may be encrypted. */
const encryptable = (s: Settings) => ['ir', 'p1', 'mbus'].includes(sourceOf(s));

/** Parts and wires of the interface. */
function wiring(source: Source, uid: string, settings: Settings, out: Contributor) {
	const esp = (pin: string) => ({ node: 'slot:main', pin });
	const at = (pin: string, part = uid) => ({ node: `part:${part}`, pin });
	const rx = esp(`gpio:${settings.rx}`);
	const power = {
		from: esp('3V3'),
		to: at('VCC'),
		label: '3.3 V',
		color: '#ef4444'
	};
	const ground = { from: esp('GND'), to: at('GND'), label: 'Ground', color: '#64748b' };

	switch (source) {
		case 'pulse':
			out.part({
				id: uid,
				name: 'Pulse sensor',
				subtitle: 'light sensor, digital out',
				pins: [
					{ label: 'VCC', kind: 'power' },
					{ label: 'GND', kind: 'gnd' },
					{ label: 'OUT', kind: 'ctrl', functions: ['DO'] }
				],
				note: 'Tape the light sensor over the meter’s blinking LED, shielded from other light, and turn its trimmer until its own LED blinks along. For an S0 output leave out the module: S0+ to the data pin, S0− to ground, no resistor needed.'
			});
			out.wire(power, ground, { from: at('OUT'), to: rx, label: 'Pulses', color: '#14b8a6' });
			break;
		case 'ir':
			out.part({
				id: uid,
				name: 'IR reading head',
				subtitle: 'Volkszähler style, TTL (3.3 V)',
				pins: [
					{ label: 'VCC', kind: 'power' },
					{ label: 'GND', kind: 'gnd' },
					{ label: 'TX', kind: 'ctrl', functions: ['head sends'] },
					{ label: 'RX', kind: 'ctrl', functions: ['head receives'] }
				],
				note: 'The magnet holds it on the meter’s infrared interface, usually with the cable pointing down. German meters show power and decimals only after unlocking them with the PIN from the grid operator and switching “Inf” to on. RX is only needed for meters that send on request.'
			});
			out.wire(power, ground, {
				from: at('TX'),
				to: rx,
				label: 'Head TX → data pin',
				color: '#3b82f6'
			});
			if (Number(settings.tx) >= 0)
				out.wire({
					from: esp(`gpio:${settings.tx}`),
					to: at('RX'),
					label: 'Request pin → head RX',
					color: '#f59e0b'
				});
			break;
		case 'p1': {
			const pullUp = `${uid}-r1`;
			out.part({
				id: uid,
				name: 'P1 / HAN port',
				subtitle: 'RJ12, 6 pins',
				pins: [
					{ label: '1', kind: 'power', functions: ['+5 V'] },
					{ label: '2', kind: 'ctrl', functions: ['data request'] },
					{ label: '3', kind: 'gnd', functions: ['data ground'] },
					{ label: '4', kind: 'nc', reserved: 'not used' },
					{ label: '5', kind: 'ctrl', functions: ['data'] },
					{ label: '6', kind: 'gnd', functions: ['power ground'] }
				],
				note: 'Sweden, Netherlands, Belgium, Luxembourg, Denmark and others. The port may have to be switched on by the grid operator. It powers the ESP32 with up to 250 mA: put a 470 µF capacitor between 5V and GND for Wi-Fi’s peaks. Older Dutch meters (DSMR 2–4) have no power on pin 1: supply the ESP32 over USB and connect pin 2 to its 5V. Never connect pin 1 while USB is plugged in. An RJ45 HAN port is M-Bus: pick that interface.'
			});
			out.part({
				id: pullUp,
				name: 'R1 4.7 kΩ',
				subtitle: 'pull-up of the data line',
				pins: [
					{ label: '1', kind: 'ctrl' },
					{ label: '2', kind: 'power' }
				]
			});
			out.wire(
				{ from: at('1'), to: esp('5V'), label: 'Port 5 V → ESP 5V', color: '#ef4444' },
				{ from: at('1'), to: at('2'), label: '5 V → data request', color: '#f97316' },
				{ from: at('3'), to: esp('GND'), label: 'Data ground', color: '#64748b' },
				{ from: at('6'), to: esp('GND'), label: 'Power ground', color: '#475569' },
				{ from: at('5'), to: rx, label: 'Data', color: '#3b82f6' },
				{ from: rx, to: at('1', pullUp), label: 'Data → R1', color: '#60a5fa' },
				{ from: at('2', pullUp), to: esp('3V3'), label: 'R1 → 3.3 V', color: '#f87171' }
			);
			break;
		}
		case 'mbus':
			out.part({
				id: uid,
				name: 'M-Bus slave module',
				subtitle: 'M-Bus ↔ TTL, e.g. TSS721',
				pins: [
					{ label: 'VCC', kind: 'power' },
					{ label: 'GND', kind: 'gnd' },
					{ label: 'TX', kind: 'ctrl', functions: ['module sends'] }
				],
				outer: [
					{ label: 'M1', kind: 'ctrl' },
					{ label: 'M2', kind: 'ctrl' }
				],
				note: 'Norway, Austria, Switzerland and others. It must be a slave module: a master module feeds the bus itself. If TX has 5 V, use a level converter.'
			});
			out.part({
				id: `${uid}-port`,
				name: 'HAN port',
				subtitle: 'RJ45 (Norway) or RJ12 (Austria)',
				pins: [
					{ label: 'M-Bus +', kind: 'ctrl' },
					{ label: 'M-Bus −', kind: 'ctrl' }
				],
				note: 'RJ45: pins 1 and 2. RJ12: pins 3 and 4. Either way round. Up to 40 V: never connect it to the ESP32 directly. The grid operator switches the port on, in Austria it also gives you the key.'
			});
			out.wire(
				power,
				ground,
				{ from: at('TX'), to: rx, label: 'Module TX → data pin', color: '#3b82f6' },
				{
					from: at('M-Bus +', `${uid}-port`),
					to: at('M1'),
					label: 'M-Bus',
					color: '#a855f7'
				},
				{
					from: at('M-Bus −', `${uid}-port`),
					to: at('M2'),
					label: 'M-Bus',
					color: '#c084fc'
				}
			);
			break;
		case 'tic':
			out.part({
				id: uid,
				name: 'TIC optocoupler',
				subtitle: 'SFH620A or TIC module',
				pins: [
					{ label: 'VCC', kind: 'power' },
					{ label: 'GND', kind: 'gnd' },
					{ label: 'OUT', kind: 'ctrl' }
				],
				outer: [
					{ label: 'I1', kind: 'ctrl' },
					{ label: 'I2', kind: 'ctrl' }
				],
				note: 'To terminals I1 and I2 of the Linky, either way round. Built yourself: 1.2 kΩ in series with the LED side, 1 kΩ from OUT to 3.3 V. Linky tells apparent power (VA), shown as W.'
			});
			out.wire(power, ground, { from: at('OUT'), to: rx, label: 'TIC data', color: '#3b82f6' });
	}
}

/**
 * One peripheral for every meter: they differ in the interface (picked here, it decides the wiring)
 * and the protocol (found by the firmware), not in what they measure.
 */
export default definePeripheral({
	type: 'peripheral',
	id: 'smart-meter',
	name: 'Smart meter',
	description:
		'Reads an electricity meter: pulse LED or S0, infrared head (Volkszähler), P1 / HAN port, M-Bus or Linky TIC – a Matter Electrical Meter with power, consumption and feed-in.',
	icon: 'gauge',
	category: 'sensor',
	version: '1.0.0',
	multiple: true,
	matter: {
		endpoints: [
			{
				deviceType: DEVICE_TYPE.electricalMeter,
				clusters: [CLUSTER.electricalPowerMeasurement, CLUSTER.electricalEnergyMeasurement]
			}
		]
	},
	fields: [
		{
			type: 'select',
			key: 'source',
			label: 'Interface',
			help: 'Any meter with a blinking LED works with “Pulse LED”. The others tell more: the exact reading, feed-in and phases.',
			default: 'pulse',
			options: [
				{ value: 'pulse', label: 'Pulse LED or S0 output (any country)' },
				{ value: 'ir', label: 'Infrared head (Germany, older meters elsewhere)' },
				{ value: 'p1', label: 'P1 / HAN port, RJ12 (Sweden, Netherlands, Belgium …)' },
				{ value: 'mbus', label: 'HAN port with M-Bus (Norway, Austria, Switzerland …)' },
				{ value: 'tic', label: 'Linky TIC (France)' }
			]
		},
		{
			type: 'gpio',
			key: 'rx',
			label: 'Data pin (from the meter)',
			use: 'input',
			role: 'uart-rx',
			default: -1
		},
		{
			type: 'gpio',
			key: 'tx',
			label: 'Request pin (optional)',
			help: 'To the head’s RX, for meters that only send when asked.',
			use: 'output',
			role: 'uart-tx',
			optional: true,
			default: -1,
			advanced: true,
			when: (s) => s.source === 'ir'
		},
		{
			type: 'boolean',
			key: 'activeHigh',
			label: 'Sensor output is high during a pulse',
			help: 'Off for S0 and most light sensor modules.',
			default: false,
			advanced: true,
			when: pulses
		},
		{
			type: 'number',
			key: 'pulses',
			label: 'Pulses per kWh',
			help: 'Printed next to the LED, e.g. 1000 imp/kWh. US meters state Kh (Wh per pulse): 1000 ÷ Kh.',
			default: 1000,
			min: 0.1,
			max: 100000,
			perDevice: true,
			when: pulses
		},
		{
			type: 'number',
			key: 'reading',
			label: 'Meter reading',
			help: 'What the meter shows now. Counting starts there; changing it starts again from the new value.',
			unit: 'kWh',
			default: 0,
			min: 0,
			max: 1e9,
			perDevice: true,
			when: pulses
		},
		{
			type: 'number',
			key: 'debounce',
			label: 'Debounce',
			help: 'Quiet time before a pulse.',
			unit: 'ms',
			default: 10,
			min: 0,
			max: 1000,
			integer: true,
			advanced: true,
			perDevice: true,
			when: pulses
		},
		{
			type: 'text',
			key: 'key',
			label: 'Encryption key',
			help: 'Only if the meter encrypts (Austria, Luxembourg, parts of Denmark and Switzerland): 32 hex digits from the grid operator.',
			default: '',
			secret: true,
			pattern: { regex: /^[0-9a-fA-F]{32}$/, message: 'The key has 32 hex digits (0–9, A–F).' },
			perDevice: true,
			when: encryptable
		},
		{
			type: 'select',
			key: 'format',
			label: 'Serial format',
			help: 'Automatic tries the usual ones, which takes up to two minutes after a start.',
			default: 'auto',
			options: [
				{ value: 'auto', label: 'Automatic' },
				{ value: '115200n', label: '115200 baud, 8N1' },
				{ value: '38400n', label: '38400 baud, 8N1' },
				{ value: '19200n', label: '19200 baud, 8N1 / 7E1' },
				{ value: '9600n', label: '9600 baud, 8N1 / 7E1' },
				{ value: '2400e', label: '2400 baud, 8E1' },
				{ value: '2400n', label: '2400 baud, 8N1 / 7E1' },
				{ value: '1200n', label: '1200 baud, 8N1 / 7E1' },
				{ value: '300n', label: '300 baud, 8N1 / 7E1' }
			],
			advanced: true,
			perDevice: true,
			when: serial
		},
		{
			type: 'number',
			key: 'interval',
			label: 'Report every',
			unit: 's',
			default: 10,
			min: 1,
			max: 3600,
			integer: true,
			advanced: true,
			perDevice: true
		}
	],
	contribute({ settings, instance, cfg }, out) {
		const { uid, name } = instance;
		const source = sourceOf(settings);
		const tx = source === 'ir' ? Number(settings.tx) : -1;
		out
			.firmware()
			.source('espm_meter.cpp', 'espm_meter.h', 'espm_meter_decode.cpp', 'espm_meter_decode.h')
			.include('"espm_meter.h"')
			.init(
				'matter',
				`espm_meter_add({${[
					cString(uid),
					cString(name),
					`ESPM_METER_${source.toUpperCase()}`,
					Number(settings.rx),
					tx,
					cfg('interval'),
					cfg('format'),
					cfg('key'),
					cfg('pulses'),
					cfg('reading'),
					cfg('debounce'),
					settings.activeHigh ? 'true' : 'false'
				].join(', ')}});`
			)
			.init('started', 'espm_meter_start();');
		wiring(source, uid, settings, out);

		const path = `/api/v1/peripherals/${uid}`;
		const state = { uid, peripheral: 'smart-meter', name, source, online: true };
		if (source === 'pulse')
			out.api(
				{
					method: 'GET',
					path,
					summary: `${name}: power and energy`,
					description:
						'`power` in W, from the time between pulses; `energy` in kWh; `pulses` since the start.',
					auth: 'token',
					response: { ...state, power: 412, energy: 12345.678, pulses: 5021 }
				},
				{
					method: 'POST',
					path,
					summary: `${name}: set the meter reading`,
					auth: 'token',
					params: [
						{
							name: 'energy',
							type: 'number',
							description: 'What the meter shows, in kWh',
							required: true,
							in: 'body'
						}
					],
					response: { ok: true }
				}
			);
		else
			out.api({
				method: 'GET',
				path,
				summary: `${name}: power, energy and phases`,
				description:
					'`power` in W, negative while feeding in; `energy` and `energyExported` in kWh; `phases` as far as the meter tells them. `age`: seconds since the last telegram. `line`: how the meter is read – for finding the right position of a reading head, watch `bytes`, `telegrams` and `errors`. `problem`: what is wrong, if anything.',
				auth: 'token',
				response: {
					...state,
					power: -1240,
					energy: 12345.678,
					energyExported: 2017.198,
					phases: [
						{ power: -420, voltage: 232.8, current: 1.8 },
						{ power: -410, voltage: 233.5, current: 1.76 },
						{ power: -410, voltage: 238.5, current: 1.72 }
					],
					age: 2,
					line: {
						format: '9600 8N1',
						protocol: 'SML',
						found: true,
						bytes: 81920,
						telegrams: 204,
						errors: 1
					}
				}
			});
	}
});
