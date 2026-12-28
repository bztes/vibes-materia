import { CLUSTER, DEVICE_TYPE, cString, definePeripheral, type Settings } from '#sdk';

/** Serial numbers of the models on 868 MHz, and of all supported ones, as in the firmware's `hoy_model()`. */
const CMT2300 = /^(1124|1125|1400|1143|1144|1146|114a|1410|1164|1166|1420|1421|1361|1382)/i;
const KNOWN = /^(11[246][0-9a-f]|10[246]2|14[0-2]0|1421|1361|1382|28[024]1)[0-9a-f]{8}$/i;

/** HMS and HMT talk on 868 MHz, HM and HERF on 2.4 GHz. */
const subGhz = (s: Settings) => s.radio === 'cmt2300';

/** Reads one inverter like Hoymiles' DTU or OpenDTU. The radio is the firmware's, the serial number each device's. */
export default definePeripheral({
	type: 'peripheral',
	id: 'hoymiles-inverter',
	name: 'Hoymiles inverter',
	description:
		'Reads a Hoymiles micro-inverter (HM, HMS, HMT, HERF) over radio by its serial number, without DTU or cloud – a Matter Solar Power device with power, energy, state and temperature. Its power limit is set in the device’s web interface or over the API.',
	icon: 'sun',
	category: 'sensor',
	version: '1.0.0',
	needs: ['ui-page:settings'],
	matter: {
		endpoints: [
			{
				deviceType: DEVICE_TYPE.solarPower,
				clusters: [CLUSTER.electricalPowerMeasurement, CLUSTER.electricalEnergyMeasurement]
			},
			{ deviceType: DEVICE_TYPE.temperatureSensor, clusters: [CLUSTER.temperatureMeasurement] }
		]
	},
	fields: [
		{
			type: 'select',
			key: 'radio',
			label: 'Inverter series',
			help: 'Decides which radio module is wired.',
			default: 'nrf24',
			options: [
				{ value: 'nrf24', label: 'HM, HERF – nRF24L01+ (2.4 GHz)' },
				{ value: 'cmt2300', label: 'HMS, HMT – CMT2300A (868 MHz)' }
			]
		},
		{
			type: 'text',
			key: 'serial',
			perDevice: true,
			label: 'Serial number',
			help: 'The 12 digits on the inverter’s label.',
			placeholder: '116180000000',
			default: '',
			required: true,
			pattern: {
				regex: KNOWN,
				message: 'Not the serial number of a supported inverter (HM, HMS, HMT or HERF): 12 digits.'
			}
		},
		// The same pins for both radios: changing the radio keeps them.
		{
			type: 'gpio',
			key: 'clk',
			label: 'Radio clock (SCK / SCLK)',
			use: 'output',
			default: -1,
			advanced: true
		},
		{
			type: 'gpio',
			key: 'data',
			label: 'Radio data (MOSI / SDIO)',
			use: 'io',
			default: -1,
			advanced: true
		},
		{
			type: 'gpio',
			key: 'cs',
			label: 'Radio chip select (CSN / CSB)',
			use: 'output',
			default: -1,
			advanced: true
		},
		{
			type: 'gpio',
			key: 'select',
			label: 'Radio enable (CE / FCSB)',
			use: 'output',
			default: -1,
			advanced: true
		},
		{
			type: 'gpio',
			key: 'miso',
			label: 'Radio data out (MISO)',
			use: 'input',
			default: -1,
			advanced: true,
			when: (s) => !subGhz(s)
		}
	],
	validate({ settings }) {
		// Only devices have a serial number.
		const serial = String(settings.serial ?? '');
		if (!KNOWN.test(serial) || CMT2300.test(serial) === subGhz(settings)) return [];
		return [
			{
				severity: 'error',
				field: 'serial',
				message: subGhz(settings)
					? 'This is an HM or HERF inverter, the firmware is for HMS and HMT.'
					: 'This is an HMS or HMT inverter, the firmware is for HM and HERF.'
			}
		];
	},
	contribute({ settings, instance, cfg }, out) {
		const { uid, name } = instance;
		const cmt = subGhz(settings);
		const pin = (key: string) => Number(settings[key]);
		const pins = [pin('clk'), pin('data'), pin('cs'), pin('select'), cmt ? -1 : pin('miso')];
		out
			.firmware()
			.source(
				'espm_hoymiles.cpp',
				'espm_hoymiles.h',
				'espm_hoymiles_proto.cpp',
				'espm_hoymiles_proto.h',
				'espm_hoymiles_radio.cpp',
				'espm_hoymiles_radio.h'
			)
			.include('"espm_hoymiles.h"')
			.init(
				'matter',
				`espm_hoymiles_init(${cString(uid)}, ${cString(name)}, ${cfg('serial')}, ${cmt}, {${pins.join(', ')}});`
			)
			.init('started', 'espm_hoymiles_start();')
			// The inverter sets its clock by our requests.
			.init('network', 'espm_time_sync("pool.ntp.org");');

		const labels = cmt
			? { clk: 'SCLK', data: 'SDIO', cs: 'CSB', select: 'FCSB' }
			: { clk: 'SCK', data: 'MOSI', cs: 'CSN', select: 'CE', miso: 'MISO' };
		const colors: Record<string, string> = {
			clk: '#3b82f6',
			data: '#f59e0b',
			cs: '#14b8a6',
			select: '#a855f7',
			miso: '#0ea5e9'
		};
		out.part({
			id: uid,
			name: cmt ? 'CMT2300A module' : 'nRF24L01+ module',
			subtitle: cmt ? '868 MHz, for HMS and HMT' : '2.4 GHz, for HM and HERF',
			pins: [
				{ label: 'VCC', kind: 'power' },
				{ label: 'GND', kind: 'gnd' },
				...Object.values(labels).map((label) => ({ label, kind: 'ctrl' as const }))
			],
			note: cmt
				? 'The 868 MHz version, with its antenna connected. GPIO1–3 stay unconnected. The inverter answers only while the sun shines.'
				: 'It must be the “+” version. 3.3 V only, with a capacitor of 10–100 µF between VCC and GND. IRQ stays unconnected. The inverter answers only while the sun shines.'
		});
		const esp = (p: string) => ({ node: 'slot:main', pin: p });
		const radio = (p: string) => ({ node: `part:${uid}`, pin: p });
		out.wire(
			{ from: esp('3V3'), to: radio('VCC'), label: '3.3 V', color: '#ef4444' },
			{ from: esp('GND'), to: radio('GND'), label: 'Ground', color: '#64748b' },
			...Object.entries(labels).map(([key, label]) => ({
				from: esp(`gpio:${pin(key)}`),
				to: radio(label),
				label,
				color: colors[key]
			}))
		);
		out.ui({
			page: 'settings',
			file: 'InverterWidget.svelte',
			title: name,
			tab: 'Inverter',
			order: 0,
			props: { uid }
		});
		const path = `/api/v1/peripherals/${uid}`;
		out.api({
			method: 'GET',
			path,
			summary: `${name}: power, energy and state`,
			description:
				'`power` in W (AC), `energy` in kWh since the inverter was made, `today` in kWh, `panels`: W of each input (DC). `online`: false at night, when the inverter sleeps. `age`: seconds since its last answer. `rated`: its rated power in W. `limit`: the most it may make, in W, missing while unknown. `limitState`: `ok`, `pending` (being sent) or `failed` (the inverter didn’t confirm the last change). `problem`: what is wrong, if anything.',
			auth: 'token',
			response: {
				uid,
				peripheral: 'hoymiles-inverter',
				name,
				serial: '116180000000',
				model: 'HM-1000/1200/1500',
				online: true,
				power: 412.5,
				energy: 1284.312,
				today: 1.86,
				voltage: 233.1,
				current: 1.77,
				frequency: 50.01,
				temperature: 38.2,
				panels: [108.2, 106.9, 107.4, 109.8],
				rated: 1500,
				limit: 800,
				limitState: 'ok',
				age: 3
			}
		});
		out.api({
			method: 'POST',
			path,
			summary: `${name}: limit the power`,
			description:
				'Sent to the inverter right away; `limitState` of GET tells whether it took it. 409 while the inverter sleeps.',
			auth: 'token',
			params: [
				{
					name: 'limit',
					type: 'number',
					description: 'W, from 0 to the rated power',
					required: true,
					in: 'body'
				},
				{
					name: 'permanent',
					type: 'boolean',
					description:
						'`true`: the inverter stores it. Default `false`: until it loses its power at night. Leave it out when changing the limit often, storing wears the inverter’s memory',
					in: 'body'
				}
			],
			response: { ok: true }
		});
	}
});
