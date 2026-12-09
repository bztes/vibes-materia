import { CLUSTER, DEVICE_TYPE, definePeripheral, type Issue } from '#sdk';

/**
 * Panasonic indoor units with CN-CNT (control) and CN-TH (sensors). A PWM feed through an RC shifts
 * the room thermistor's voltage on CN-TH; released, the unit reads its own sensor. The firmware
 * measures which voltage the unit reads as which temperature itself, with the unit off.
 */
export default definePeripheral({
	type: 'peripheral',
	id: 'panasonic-heatpump',
	name: 'Panasonic heat pump',
	description:
		'Panasonic air conditioner / heat pump on CN-CNT (replaces the CZ-TACG1 adapter, no cloud), with the room temperature of a linked Matter sensor fed in on CN-TH – its own sensor stays as the fallback.',
	icon: 'heater',
	category: 'climate',
	version: '1.0.0',
	author: 'Materia',
	matter: {
		endpoints: [
			{
				deviceType: DEVICE_TYPE.roomAirConditioner,
				clusters: [CLUSTER.onOff, CLUSTER.thermostat, CLUSTER.fanControl]
			}
		]
	},
	fields: [
		{
			type: 'gpio',
			key: 'rx',
			label: 'CN-CNT RX (from the unit’s TX)',
			use: 'input',
			role: 'uart-rx',
			default: -1
		},
		{
			type: 'gpio',
			key: 'tx',
			label: 'CN-CNT TX (to the unit’s RX)',
			use: 'output',
			role: 'uart-tx',
			default: -1
		},
		{
			type: 'gpio',
			key: 'pwm',
			label: 'Room temperature feed to CN-TH (PWM)',
			help: 'Drives CN-TH only while a linked sensor or REST supplies the room temperature, floats otherwise: no strapping pin.',
			use: 'output',
			default: -1
		},
		{
			type: 'gpio',
			key: 'sense',
			label: 'CN-TH voltage readback (ADC1)',
			help: 'Calibrates the feed with the unit off, checks the wiring before feeding and holds the fed temperature.',
			use: 'analog',
			default: -1
		},
		{
			type: 'number',
			key: 'poll',
			label: 'Read the unit’s state every',
			help: 'Power, mode, setpoint and temperatures over CN-CNT. A linked sensor isn’t polled: it reports changes itself.',
			unit: 's',
			default: 5,
			min: 2,
			max: 60,
			integer: true,
			advanced: true,
			perDevice: true
		},
		{
			type: 'number',
			key: 'timeout',
			label: 'Keep a room temperature sent over REST for',
			help: 'Without a new value it’s dropped: then the linked sensor, or the unit’s own thermistor, is used again.',
			unit: 'min',
			default: 15,
			min: 1,
			max: 1440,
			integer: true,
			advanced: true,
			perDevice: true
		}
	],
	validate({ settings }) {
		const pins = ['rx', 'tx', 'pwm', 'sense'].map((k) => [k, Number(settings[k])] as const);
		const seen = new Map<number, string>();
		const issues: Omit<Issue, 'scope'>[] = [];
		for (const [key, pin] of pins) {
			if (pin < 0) continue;
			if (seen.has(pin))
				issues.push({
					severity: 'error',
					field: key,
					message: `Same pin as ${seen.get(pin)?.toUpperCase()}.`
				});
			else seen.set(pin, key);
		}
		return issues;
	},
	contribute({ settings, instance, cfg }, out) {
		const { uid, name } = instance;
		out
			.firmware()
			.source('espm_pac.cpp', 'espm_pac.h')
			.include('"espm_pac.h"')
			.define({
				ESPM_PAC_RX: Number(settings.rx),
				ESPM_PAC_TX: Number(settings.tx),
				ESPM_PAC_PWM: Number(settings.pwm),
				ESPM_PAC_SENSE: Number(settings.sense),
				ESPM_PAC_POLL_S: cfg('poll'),
				ESPM_PAC_TIMEOUT_MIN: cfg('timeout'),
				ESPM_PAC_UID: uid
			})
			// A hung firmware resets instead of feeding on: the reset releases CN-TH.
			.sdkconfig({ CONFIG_ESP_TASK_WDT_PANIC: true, CONFIG_ESP_TASK_WDT_TIMEOUT_S: 10 })
			.init('matter', 'espm_pac_init();')
			.init('started', 'espm_pac_start();');

		const conv = `${uid}-lvl`;
		const th = `${uid}-th`;
		const id = (n: string) => `${uid}-${n}`;
		out.part({
			id: conv,
			name: 'Level converter',
			subtitle: '3.3 V ↔ 5 V (BSS138), 2 channels used',
			pins: [
				{ label: 'LV', kind: 'power' },
				{ label: 'LV1', kind: 'ctrl' },
				{ label: 'LV2', kind: 'ctrl' },
				{ label: 'GND', kind: 'gnd' }
			],
			outer: [
				{ label: 'HV', kind: 'power' },
				{ label: 'HV1', kind: 'ctrl' },
				{ label: 'HV2', kind: 'ctrl' },
				{ label: 'GND', kind: 'gnd' }
			],
			note: 'LV side to the ESP32 (3.3 V), HV side to CN-CNT (5 V). Never connect CN-CNT to the ESP32 directly.'
		});
		out.part({
			id: uid,
			name: 'Indoor unit CN-CNT',
			subtitle: '5-pin service connector',
			pins: [
				{ label: '5V', kind: 'power' },
				{ label: 'TX', kind: 'ctrl', functions: ['unit sends'] },
				{ label: 'RX', kind: 'ctrl', functions: ['unit receives'] },
				{ label: 'GND', kind: 'gnd' },
				{ label: '12V', kind: 'nc', reserved: 'not used' }
			],
			note: 'Pin order differs between units: find GND, 5 V and 12 V with a multimeter first (leave 12 V unconnected). Switch the unit off at the breaker before opening it.'
		});
		const two = (n: string, name: string, subtitle: string, note?: string) =>
			out.part({
				id: id(n),
				name,
				subtitle,
				pins: [{ label: '1', kind: 'ctrl' }],
				outer: [{ label: '2', kind: n.startsWith('c') ? 'gnd' : 'ctrl' }],
				note
			});
		two('r1', 'R1 4.7 kΩ', 'feed, ¼ W');
		two(
			'c1',
			'C1 1 µF',
			'ceramic or film, ≥ 10 V',
			'R1/C1 smooth the PWM to a DC level; R1 + R2 set how far it shifts the sensor (about −19 / +9 °C at 20 °C on a CS-HZ25ZKE).'
		);
		two('r2', 'R2 4.7 kΩ', 'feed, ¼ W');
		two('r3', 'R3 100 kΩ', 'measuring, ¼ W');
		two(
			'c2',
			'C2 100 nF',
			'ceramic, at the ESP32 pin',
			'R3/C2 feed the ADC; 100 kΩ barely loads the sensor line.'
		);
		out.part({
			id: th,
			name: 'Indoor PCB CN-TH',
			subtitle: 'sensor connector, sensor stays plugged in',
			pins: [
				{ label: 'SIG', kind: 'ctrl', functions: ['room sensor, to the MCU'] },
				{ label: '5V', kind: 'nc', reserved: 'room sensor supply, don’t connect' },
				{ label: 'other', kind: 'nc', reserved: 'other sensors' }
			],
			note: 'CS-HZ25ZKE: pin 1 SIG, pin 2 5 V (circuit diagram in the service manual). Solder to the back of pin 1 or to its pad, nothing is cut. Before connecting: pin 1 to GND reads about 2.2 V at 20 °C, pin 2 5 V. Once the unit has been off for 10 min, the firmware calibrates the feed (about 40 min, leave it off); then it feeds only after its own reading matches the unit’s.'
		});
		const esp = (pin: string) => ({ node: 'slot:main', pin });
		const lvl = (pin: string) => ({ node: `part:${conv}`, pin });
		const unit = (pin: string) => ({ node: `part:${uid}`, pin });
		const cnth = (pin: string) => ({ node: `part:${th}`, pin });
		const part = (n: string, pin: string) => ({ node: `part:${id(n)}`, pin });
		out.wire(
			{ from: unit('5V'), to: lvl('HV'), label: 'Unit 5 V → HV', color: '#ef4444' },
			{
				from: lvl('HV'),
				to: esp('5V'),
				label: 'Unit 5 V → ESP 5V (no USB at the same time!)',
				color: '#f87171'
			},
			{ from: esp('3V3'), to: lvl('LV'), label: 'ESP 3V3 → LV (reference)', color: '#f97316' },
			{ from: esp('GND'), to: lvl('GND'), label: 'Ground', color: '#64748b' },
			{ from: lvl('GND'), to: unit('GND'), label: 'Ground (unit)', color: '#475569' },
			{ from: unit('TX'), to: lvl('HV1'), label: 'Unit TX → HV1', color: '#3b82f6' },
			{ from: lvl('LV1'), to: esp(`gpio:${settings.rx}`), label: 'LV1 → ESP RX', color: '#60a5fa' },
			{ from: esp(`gpio:${settings.tx}`), to: lvl('LV2'), label: 'ESP TX → LV2', color: '#f59e0b' },
			{ from: lvl('HV2'), to: unit('RX'), label: 'HV2 → unit RX', color: '#fbbf24' },
			{
				from: esp(`gpio:${settings.pwm}`),
				to: part('r1', '1'),
				label: 'ESP PWM → R1',
				color: '#14b8a6'
			},
			{ from: part('r1', '2'), to: part('c1', '1'), label: 'R1 → C1', color: '#14b8a6' },
			{ from: part('c1', '2'), to: esp('GND'), label: 'C1 → ground', color: '#475569' },
			{ from: part('r1', '2'), to: part('r2', '1'), label: 'R1 → R2', color: '#14b8a6' },
			{ from: part('r2', '2'), to: cnth('SIG'), label: 'R2 → CN-TH SIG', color: '#0ea5e9' },
			{
				from: esp(`gpio:${settings.sense}`),
				to: part('r3', '1'),
				label: 'ESP ADC → R3',
				color: '#a855f7'
			},
			{
				from: esp(`gpio:${settings.sense}`),
				to: part('c2', '1'),
				label: 'ESP ADC → C2',
				color: '#a855f7'
			},
			{ from: part('c2', '2'), to: esp('GND'), label: 'C2 → ground', color: '#475569' },
			{ from: part('r3', '2'), to: cnth('SIG'), label: 'R3 → CN-TH SIG', color: '#c084fc' }
		);
		out.api(
			{
				method: 'GET',
				path: `/api/v1/peripherals/${uid}`,
				summary: `${name}: state reported by the unit`,
				description:
					'`running`: `heat`, `cool`, `fan` or `idle`; `watts` (outdoor unit) and `amps` (compressor) are 0 while it is stopped; `coil` and `humidity` only on units that report them. `room.source`: what the unit regulates on – `unit` (its own sensor), `sensor` (the linked Matter sensor) or `manual` (set here). `room.calibration.state`: `none`, `running` (with `phase`) or `done` (with `points` and the range `from` / `to` in °C); `error` after a failed one. `room.check`: CN-TH reads like the unit (feeding allowed). `room.own`: the unit’s sensor, last read while not feeding. `room.correction`: learned offset in °C. `room.volts` / `room.duty`: CN-TH voltage and feed.',
				auth: 'token',
				response: {
					uid,
					peripheral: 'panasonic-heatpump',
					online: true,
					power: true,
					mode: 'heat',
					target: 21.5,
					fan: 'auto',
					inside: 20.0,
					outside: 3.0,
					running: 'heat',
					defrost: false,
					coil: 38,
					watts: 840,
					amps: 3.8,
					room: {
						source: 'sensor',
						calibration: { state: 'done', points: 31, from: 4.5, to: 34.5 },
						sensor: 20.37,
						check: true,
						own: 23.4,
						correction: -0.42,
						volts: 2.243,
						duty: 0.512
					}
				}
			},
			{
				method: 'POST',
				path: `/api/v1/peripherals/${uid}`,
				summary: `${name}: change settings`,
				description: 'Only the given fields change.',
				auth: 'token',
				params: [
					{ name: 'power', type: 'boolean', description: 'On/off', in: 'body' },
					{
						name: 'mode',
						type: 'string',
						description: 'auto | heat | cool | dry | fan',
						in: 'body'
					},
					{ name: 'target', type: 'number', description: '16–30 °C in 0.5 steps', in: 'body' },
					{ name: 'fan', type: 'string', description: 'auto | 1 … 5', in: 'body' },
					{
						name: 'room',
						type: 'number',
						description:
							'Room temperature in °C, used instead of the linked sensor until it is older than the set time; `null` drops it',
						in: 'body'
					},
					{
						name: 'calibrate',
						type: 'boolean',
						description:
							'`true` calibrates CN-TH again (about 40 min; the unit must be off, else 409), `false` stops it. The first one starts on its own once the unit has been off for 10 min',
						in: 'body'
					}
				],
				response: { ok: true }
			}
		);
		out.note(
			'Heat pump: unplug the CZ-TACG1 adapter if one is connected – only one device may talk on CN-CNT. Link the room sensor in the hub (Settings → Devices → edit the heat pump). Leave the unit off for about 50 min after installing: it calibrates CN-TH.'
		);
	}
});
