import type { Story } from '#sdk/device-ui';
import * as caps from './capabilities';
import AccountsWidget from './ui/accounts/AccountsWidget.svelte';
import AutomationsWidget from './ui/automations/AutomationsWidget.svelte';
import DeviceSettingsWidget from './ui/devices/DeviceSettingsWidget.svelte';
import DashboardWidget from './ui/dashboard/DashboardWidget.svelte';

const ok = { ok: true };
/** The hub's clock in the automation stories. */
const STORY_NOW = 1793950320;

const AUTOMATION_NODES = [
	{
		id: 16,
		name: 'Desk lamp',
		state: 'online',
		online: true,
		endpoints: [
			{
				id: 1,
				deviceTypes: [0x010c],
				clusters: [0x06, 0x08, 0x0300],
				on: true,
				level: 180,
				colorTemperature: 370,
				colorTempMin: 153,
				colorTempMax: 454
			}
		]
	},
	{
		id: 19,
		name: 'Relay board',
		state: 'online',
		online: true,
		endpoints: [
			{ id: 1, deviceTypes: [0x010a], clusters: [0x06], on: false },
			{ id: 2, deviceTypes: [0x010a], clusters: [0x06], on: true }
		]
	},
	{
		id: 22,
		name: 'Hallway remote',
		state: 'online',
		online: true,
		endpoints: [
			{ id: 1, deviceTypes: [0x000f], clusters: [0x3b], switchFeatures: 0x1e },
			{ id: 2, deviceTypes: [0x000f], clusters: [0x3b], switchFeatures: 0x1e }
		]
	},
	{
		id: 25,
		name: 'Living room window',
		state: 'online',
		online: true,
		endpoints: [{ id: 1, deviceTypes: [0x0015], clusters: [0x45], stateValue: true }]
	},
	{
		id: 26,
		name: 'Living room thermostat',
		state: 'online',
		online: true,
		endpoints: [
			{
				id: 1,
				deviceTypes: [0x0301],
				clusters: [0x0201],
				localTemperature: 20.5,
				systemMode: 4,
				heatingSetpoint: 21,
				controlSequence: 2
			}
		]
	}
];

const SCENES = {
	max: 16,
	scenes: [
		{
			id: 1,
			name: 'Morning',
			owner: 'admin',
			ownerId: 0,
			mine: true,
			access: 15,
			share: { '*': 5 },
			active: true,
			members: [{ node: 16, endpoint: 1, on: true, level: 230, colorTemperature: 250 }]
		},
		{
			id: 2,
			name: 'Movie night',
			owner: 'admin',
			ownerId: 0,
			mine: true,
			access: 15,
			share: { g1: 7, g2: 5 },
			active: false,
			members: [
				{ node: 16, endpoint: 1, on: true, level: 50, colorTemperature: 454 },
				{ node: 19, endpoint: 2, on: false }
			]
		},
		{
			id: 3,
			name: 'Balcony',
			owner: 'anna',
			ownerId: 2,
			mine: false,
			access: 15,
			share: {},
			active: false,
			members: [{ node: 19, endpoint: 1, on: true }]
		}
	]
};

/** The previews' hub has automations: every capability. */
export const capabilities = [caps.DEVICES, caps.SCENES, caps.AUTOMATIONS];
const ALL_CAPS = ['devices', 'scenes', 'automations', 'admin'];

/** A family: parents add devices and share with everyone, kids use what is shared with them. */
const ACCOUNTS = {
	accounts: [
		{ id: 0, name: 'admin', admin: true, caps: ALL_CAPS, allCaps: ALL_CAPS, builtin: true },
		{ id: 1, name: 'maria', admin: true, caps: ALL_CAPS, allCaps: ALL_CAPS, groups: [1] },
		{
			id: 4,
			name: 'tom',
			admin: false,
			caps: [],
			allCaps: ['devices', 'scenes', 'automations'],
			groups: [1]
		},
		{ id: 2, name: 'anna', admin: false, caps: [], allCaps: [], groups: [2] },
		{ id: 5, name: 'lea', admin: false, caps: [], allCaps: [], groups: [2] },
		{ id: 3, name: 'guest', admin: false, caps: [], allCaps: [], groups: [] }
	],
	groups: [
		{ id: 1, name: 'Parents', caps: ['devices', 'scenes', 'automations'], members: [1, 4] },
		{ id: 2, name: 'Kids', caps: [], members: [2, 5] }
	]
};

/** A hub with automations of every kind. */
const AUTOMATIONS_API = {
	'POST /api/v1/controller/automations': { ok: true, id: 4 },
	'/api/v1/auth/accounts': ACCOUNTS,
	'/api/v1/controller/automations': {
		clock: { synced: true, minute: 452, weekday: 5, zone: 'CET', now: STORY_NOW },
		max: 32,
		rules: [
			{
				id: 5,
				name: 'Tea',
				enabled: true,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: true,
				trigger: { type: 'once', at: STORY_NOW + 8 * 60 },
				actions: [{ type: 'endpoint', node: 19, endpoint: 1, command: 'off' }]
			},
			{
				id: 1,
				lastRun: STORY_NOW - 5 * 60,
				name: '',
				enabled: true,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: true,
				trigger: { type: 'button', node: 22, endpoint: 1, gesture: 'press' },
				actions: [{ type: 'endpoint', node: 16, endpoint: 1, command: 'toggle' }]
			},
			{
				id: 2,
				lastRun: STORY_NOW - 32 * 60,
				name: 'Morning',
				tags: ['Bedroom'],
				enabled: true,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: true,
				trigger: { type: 'time', minute: 420, days: 0x3e },
				actions: [{ type: 'scene', scene: 1, command: 'activate' }]
			},
			{
				id: 3,
				lastRun: STORY_NOW - 3 * 86400,
				name: 'Night light',
				tags: ['Bedroom', 'Lights'],
				enabled: false,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: false,
				trigger: { type: 'time', minute: 1350, days: 0x7f },
				actions: [{ type: 'endpoint', node: 16, endpoint: 1, command: 'level', level: 25 }]
			},
			{
				id: 4,
				lastRun: STORY_NOW - 2 * 86400,
				name: '',
				enabled: true,
				owner: 'anna',
				ownerId: 2,
				mine: false,
				access: 15,
				active: false,
				problem: 'no access to the device any more',
				trigger: { type: 'button', node: 22, endpoint: 2, gesture: 'double' },
				actions: [{ type: 'endpoint', node: 19, endpoint: 2, command: 'off' }]
			},
			{
				id: 6,
				lastRun: STORY_NOW - 4 * 3600,
				name: 'Airing',
				tags: ['Living room'],
				enabled: true,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: true,
				trigger: {
					type: 'value',
					node: 25,
					endpoint: 1,
					key: 'stateValue',
					below: 0.5,
					for: 120
				},
				actions: [
					{
						type: 'write',
						node: 26,
						endpoint: 1,
						cluster: 0x0201,
						attribute: 0x1c,
						valueType: 'U8',
						value: 0,
						preset: 'systemMode',
						arg: 0
					}
				]
			},
			{
				id: 7,
				name: '',
				enabled: true,
				owner: 'admin',
				ownerId: 0,
				mine: true,
				access: 15,
				active: true,
				trigger: {
					type: 'value',
					node: 26,
					endpoint: 1,
					key: 'localTemperature',
					below: 18,
					hysteresis: 0.5
				},
				actions: [
					{
						type: 'write',
						node: 26,
						endpoint: 1,
						cluster: 0x0201,
						attribute: 0x12,
						valueType: 'I16',
						value: 2200,
						preset: 'heatingSetpoint',
						arg: 22
					}
				]
			}
		]
	},
	'/api/v1/controller/scenes': SCENES,
	'/api/v1/controller/nodes': { nodes: AUTOMATION_NODES }
};

/** Scenes to list, make and activate. */
const SCENES_API = {
	'POST /api/v1/controller/scenes': { ok: true, id: 4 },
	'POST /api/v1/controller/scenes/1/activate': { ok: true, skipped: 0 },
	'POST /api/v1/controller/scenes/2/activate': { ok: true, skipped: 0 },
	'POST /api/v1/controller/scenes/3/activate': { ok: true, skipped: 0 },
	'/api/v1/auth/accounts': ACCOUNTS,
	'/api/v1/controller/scenes': SCENES
};

export default [
	{
		name: 'Devices',
		component: DashboardWidget,
		// The previews' dashboard: scenes as with automations on, Morning in Living room.
		props: { scenes: true },
		wide: true,
		plain: true,
		api: {
			'POST /api/v1/controller/invoke': ok,
			'POST /api/v1/controller/write': ok,
			...SCENES_API,
			'/api/v1/controller/nodes': {
				nodes: [
					{
						id: 16,
						name: 'Desk lamp',
						state: 'online',
						online: true,
						tags: ['Living room', 'Lights'],
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x010c],
								clusters: [0x03, 0x04, 0x06, 0x08, 0x1d, 0x0300],
								on: true,
								level: 180,
								colorTemperature: 370,
								colorTempMin: 153,
								colorTempMax: 500
							}
						]
					},
					{
						id: 17,
						name: 'Heat pump',
						state: 'online',
						online: true,
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x0072],
								clusters: [0x03, 0x04, 0x06, 0x1d, 0x0201, 0x0202],
								on: true,
								localTemperature: 20.5,
								systemMode: 4,
								heatingSetpoint: 22,
								coolingSetpoint: 22,
								controlSequence: 4,
								fanMode: 5
							}
						]
					},
					{
						id: 18,
						name: 'Living room climate',
						state: 'online',
						online: true,
						tags: ['Living room'],
						battery: 18,
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x0302],
								temperature: 21.42
							},
							{
								id: 2,
								deviceTypes: [0x0307],
								humidity: 47.8
							}
						]
					},
					{
						id: 19,
						name: 'Relay board',
						state: 'online',
						online: true,
						endpoints: [
							{ id: 1, deviceTypes: [0x010a], on: true, name: 'Terrace lights', tags: ['Terrace'] },
							{ id: 2, deviceTypes: [0x010a], on: false }
						]
					},
					{
						id: 28,
						name: 'Desk strip',
						state: 'online',
						online: true,
						tags: ['Office'],
						endpoints: [
							{ id: 1, deviceTypes: [0x010a], clusters: [0x06], on: true, name: 'Monitor' },
							{ id: 2, deviceTypes: [0x010a], clusters: [0x06], on: false },
							{
								id: 3,
								deviceTypes: [0x010a],
								clusters: [0x06],
								on: true,
								name: 'Coffee machine',
								tags: ['Kitchen']
							},
							...[
								[4, 45.2, 31.7],
								[5, 0, 2.04],
								[6, 1180, 96.31]
							].map(([id, power, energy]) => ({
								id,
								deviceTypes: [0x0510],
								clusters: [0x90, 0x91, 0x9c],
								measures: [id - 3],
								power,
								energy
							})),
							{
								id: 7,
								deviceTypes: [0x0510],
								clusters: [0x90, 0x91, 0x9c],
								power: 1225.2,
								energy: 130.05
							}
						]
					},
					{
						id: 20,
						name: 'Front door',
						state: 'online',
						online: true,
						tags: ['Hallway'],
						batteryLevel: 'critical',
						endpoints: [{ id: 1, deviceTypes: [0x0015], stateValue: false }]
					},
					{
						id: 21,
						name: 'Bedroom blind',
						state: 'online',
						online: true,
						endpoints: [{ id: 1, deviceTypes: [0x0202], closedPercent: 35 }]
					},
					{
						id: 22,
						name: 'Hallway switch',
						state: 'online',
						online: true,
						tags: ['Hallway'],
						endpoints: [{ id: 1, deviceTypes: [0x0103], clusters: [0x03, 0x1d] }]
					},
					{
						id: 25,
						name: 'Washing machine',
						state: 'online',
						online: true,
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x010a, 0x0510],
								clusters: [0x06, 0x90, 0x91],
								on: true,
								power: 412.6,
								energy: 183.42
							}
						]
					},
					{
						id: 26,
						name: 'Smart meter',
						state: 'online',
						online: true,
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x0514],
								clusters: [0x90, 0x91],
								power: -1240.4,
								energy: 12345.6,
								energyExported: 2017.2
							}
						]
					},
					{
						id: 27,
						name: 'Solar roof',
						state: 'online',
						online: true,
						endpoints: [
							{
								id: 1,
								deviceTypes: [0x0017, 0x0011, 0x0510],
								clusters: [0x2f, 0x90, 0x91],
								power: -412.5,
								energyExported: 1284.3
							},
							{ id: 2, deviceTypes: [0x0302], clusters: [0x402], temperature: 38.2 }
						]
					},
					{
						id: 23,
						name: 'Balcony plug',
						state: 'offline',
						online: false,
						endpoints: []
					},
					{
						id: 24,
						name: 'New sensor',
						state: 'connecting',
						online: false,
						endpoints: []
					}
				]
			}
		}
	},
	{
		name: 'Devices (empty)',
		component: DashboardWidget,
		api: { '/api/v1/controller/nodes': { nodes: [] } }
	},
	{
		name: 'Devices (user)',
		component: DashboardWidget,
		wide: true,
		api: {
			'/api/v1/controller/nodes': {
				nodes: [
					{
						id: 16,
						name: 'Desk lamp',
						state: 'online',
						online: true,
						owner: 'tom',
						ownerId: 4,
						mine: false,
						access: 5,
						endpoints: [
							{
								id: 1,
								access: 5,
								deviceTypes: [0x0101],
								clusters: [0x03, 0x04, 0x06, 0x08, 0x1d],
								on: true,
								level: 180
							}
						]
					},
					{
						id: 19,
						name: 'Relay board',
						state: 'online',
						online: true,
						owner: 'admin',
						ownerId: 0,
						mine: false,
						access: 4,
						endpoints: [
							{ id: 1, access: 4, deviceTypes: [0x010a], on: true },
							{ id: 2, access: 5, deviceTypes: [0x010a], on: false }
						]
					}
				]
			}
		}
	},
	{
		name: 'Accounts',
		page: 'settings',
		component: AccountsWidget,
		tab: 'Accounts',
		wide: true,
		plain: true,
		paths: ['[account]', 'group/[group]'],
		props: { automations: true },
		api: {
			'/api/v1/auth/accounts': ACCOUNTS,
			'POST /api/v1/auth/accounts': {
				id: 6,
				name: 'new',
				admin: false,
				caps: [],
				allCaps: [],
				groups: [],
				login: { token: '9f2c41d07be35a68c1d4f0927a6b3e85', expiresIn: 86400 }
			},
			'POST /api/v1/auth/groups': { id: 3, name: 'Guests', caps: [], members: [] },
			'/api/v1/controller/scenes': SCENES,
			'/api/v1/controller/automations': AUTOMATIONS_API['/api/v1/controller/automations'],
			'/api/v1/controller/nodes': {
				nodes: [
					{
						id: 16,
						name: 'Desk lamp',
						state: 'online',
						online: true,
						ownerId: 1,
						owner: 'maria',
						access: 15,
						share: { '*': 5 },
						endpoints: [{ id: 1, deviceTypes: [0x0101], clusters: [0x06, 0x08] }]
					},
					{
						id: 19,
						name: 'Relay board',
						state: 'online',
						online: true,
						ownerId: 4,
						owner: 'tom',
						access: 15,
						share: { g1: 7, u2: 4 },
						endpoints: [
							{ id: 1, deviceTypes: [0x010a], share: {} },
							{ id: 2, deviceTypes: [0x010a], share: { u2: 5 } }
						]
					},
					{
						id: 21,
						name: 'Front door lock',
						state: 'offline',
						online: false,
						ownerId: 1,
						owner: 'maria',
						access: 15,
						share: { g1: 5 },
						endpoints: []
					}
				]
			}
		}
	},
	{
		name: 'Manage devices',
		page: 'settings',
		component: DeviceSettingsWidget,
		tab: 'Devices',
		wide: true,
		api: {
			'POST /api/v1/controller/pair': { ok: true, nodeId: 23 },
			'/api/v1/controller/pair': { state: 'done' },
			'/api/v1/controller/nodes': {
				nodes: [
					{
						id: 16,
						name: 'Desk lamp',
						state: 'online',
						online: true,
						tags: ['Living room', 'Lights'],
						vendor: 'IKEA of Sweden',
						product: 'KAJPLATS E27 WS',
						softwareVersion: '1.1.4',
						lastSeenAgo: 3,
						lastSeen: 1793924000,
						diagnostics: { uptime: 412000, rebootCount: 4 },
						endpoints: [{ id: 1, deviceTypes: [0x010c], clusters: [0x06, 0x08, 0x0300] }]
					},
					{
						id: 18,
						name: 'Living room climate',
						state: 'online',
						online: true,
						tags: ['Living room'],
						vendor: 'IKEA of Sweden',
						product: 'TIMMERFLOTTE',
						softwareVersion: '1.0.9',
						battery: 18,
						batteryLevel: 'warning',
						lastSeenAgo: 240,
						endpoints: [
							{ id: 1, deviceTypes: [0x0302], clusters: [0x0402] },
							{ id: 2, deviceTypes: [0x0307], clusters: [0x0405] }
						]
					},
					{
						id: 22,
						name: 'Hallway remote',
						state: 'online',
						online: true,
						tags: ['Hallway'],
						vendor: 'IKEA of Sweden',
						product: 'BILRESA',
						battery: 87,
						lastSeenAgo: 5400,
						endpoints: [{ id: 1, deviceTypes: [0x000f], clusters: [0x3b] }]
					},
					{
						id: 23,
						name: 'Balcony plug',
						state: 'offline',
						online: false,
						tags: [],
						lastSeenAgo: 190000,
						endpoints: []
					},
					{ id: 24, name: 'New sensor', state: 'connecting', online: false, endpoints: [] }
				]
			}
		}
	},
	// The page's tiles and upcoming runs, and the list of each kind, all from the same hub.
	{
		name: 'Automations',
		page: 'automations',
		component: AutomationsWidget,
		plain: true,
		paths: ['[view]'],
		api: AUTOMATIONS_API
	},
	...(
		[
			['timed', 'Timed'],
			['buttons', 'Buttons'],
			['sensors', 'Sensors']
		] as const
	).map(([view, name]) => ({
		name,
		page: 'automations',
		component: AutomationsWidget,
		plain: true,
		props: { view },
		api: AUTOMATIONS_API
	})),
	{
		name: 'Buttons (no switch, no clock)',
		page: 'automations',
		component: AutomationsWidget,
		plain: true,
		props: { view: 'buttons' },
		api: {
			'/api/v1/controller/automations': { clock: { synced: false }, max: 32, rules: [] },
			'/api/v1/controller/scenes': { max: 16, scenes: [] },
			'/api/v1/controller/nodes': {
				nodes: [
					{
						id: 16,
						name: 'Desk lamp',
						state: 'online',
						online: true,
						endpoints: [{ id: 1, deviceTypes: [0x0101], clusters: [0x06, 0x08] }]
					}
				]
			}
		}
	},
	{
		name: 'Devices with scenes',
		component: DashboardWidget,
		props: { scenes: true },
		wide: true,
		plain: true,
		api: {
			'POST /api/v1/controller/invoke': ok,
			...SCENES_API,
			// Morning in Office, Balcony in Balcony, Movie night across both: in the row above.
			'/api/v1/controller/nodes': {
				nodes: AUTOMATION_NODES.map((n) => ({
					...n,
					tags: n.id === 16 ? ['Office'] : n.id === 19 ? ['Balcony'] : ['Living room']
				}))
			}
		}
	}
] satisfies Story[];
