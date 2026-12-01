import type { Story } from '#sdk/device-ui';
import MatterWidget from './ui/MatterWidget.svelte';
import RelayWidget from './ui/RelayWidget.svelte';
import SettingsWidget from './ui/SettingsWidget.svelte';
import SystemWidget from './ui/SystemWidget.svelte';
import UpdatesWidget from './ui/UpdatesWidget.svelte';

const system = {
	uptime: 93784,
	resetReason: 'software',
	heap: { free: 84512, min: 61200 },
	psram: { free: 2015232 },
	network: { ip: '192.168.1.42', rssi: -61 }
};

const settingsGroups = [
	{
		ns: 'espm',
		name: 'Network',
		section: 'Device',
		fields: [
			{
				key: 'host',
				label: 'Hostname',
				help: 'On the network (Wi-Fi, Ethernet, mDNS). Empty: derived from the device name.',
				type: 'text',
				cfg: 'str',
				default: '',
				maxLength: 32,
				pattern: {
					source: '^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$',
					flags: '',
					message: 'Lowercase letters, digits and dashes.'
				}
			}
		]
	},
	{
		ns: 'f.wifi',
		name: 'Wi-Fi',
		section: 'Features',
		fields: [
			{
				key: 'ssid',
				label: 'Network name (SSID)',
				type: 'text',
				cfg: 'str',
				default: '',
				maxLength: 32
			},
			{ key: 'password', label: 'Password', type: 'text', cfg: 'str', default: '', secret: true },
			{
				key: 'powerSave',
				label: 'Power saving',
				type: 'select',
				cfg: 'str',
				default: 'min',
				advanced: true,
				options: [
					{ value: 'none', label: 'Off (lowest latency)' },
					{ value: 'min', label: 'Modem sleep (default)' }
				]
			}
		]
	},
	{
		ns: 'p.k3f9a1',
		name: 'Climate',
		section: 'Features',
		fields: [
			{
				key: 'interval',
				label: 'Interval',
				type: 'number',
				cfg: 'int',
				default: 30,
				min: 5,
				unit: 's',
				integer: true
			},
			{
				key: 'offset',
				label: 'Temperature offset',
				type: 'number',
				cfg: 'num',
				default: 0,
				step: 0.1,
				unit: '°C'
			}
		]
	},
	{
		ns: 'espm',
		name: 'App URL',
		section: 'App link',
		fields: [
			{
				key: 'app_url',
				label: 'App URL',
				help: 'Where the device reaches the app.',
				type: 'text',
				cfg: 'str',
				default: '',
				maxLength: 120
			}
		]
	},
	{
		ns: 'espm',
		name: 'Updates',
		description: 'New firmware after the first USB flash.',
		section: 'App link',
		fields: [
			{
				key: 'pull',
				label: 'Fetch updates from the app',
				type: 'boolean',
				cfg: 'bool',
				default: true
			},
			{
				key: 'interval',
				label: 'Check for updates every',
				type: 'number',
				cfg: 'int',
				default: 60,
				min: 5,
				max: 1440,
				integer: true,
				unit: 'min'
			}
		]
	}
];

export default [
	{
		name: 'Device settings',
		page: 'settings',
		component: SettingsWidget,
		tab: 'Settings',
		plain: true,
		props: { groups: settingsGroups },
		api: {
			'/api/v1/config': {
				values: [
					{ ns: 'espm', key: 'host', value: 'living-room' },
					{ ns: 'espm', key: 'app_url', value: 'https://materia.example.com' },
					{ ns: 'espm', key: 'pull', value: true },
					{ ns: 'espm', key: 'interval', value: 60 },
					{ ns: 'f.wifi', key: 'ssid', value: 'Home' },
					{ ns: 'f.wifi', key: 'password', value: '', set: true },
					{ ns: 'f.wifi', key: 'powerSave', value: 'min' },
					{ ns: 'p.k3f9a1', key: 'interval', value: 30 },
					{ ns: 'p.k3f9a1', key: 'offset', value: '-0.5' }
				]
			},
			'POST /api/v1/config': { ok: true }
		}
	},
	{
		name: 'Hub relay',
		page: 'settings',
		component: RelayWidget,
		tab: 'System',
		api: {
			'/api/v1/relay': {
				requests: 128,
				transfers: 3,
				bytes: 4718592,
				lastDevice: '6f1c2e4a',
				lastError: ''
			}
		}
	},
	{
		name: 'System',
		page: 'settings',
		component: SystemWidget,
		tab: 'System',
		api: { '/api/v1/system': system }
	},
	{
		name: 'Firmware',
		page: 'settings',
		component: UpdatesWidget,
		tab: 'System',
		props: { canPull: true },
		api: {
			'/api/v1/ota': {
				version: 12,
				config: '3fa9c01b2d44',
				pull: true,
				partition: 'ota_1',
				state: 'idle',
				lastCheck: 1730707200,
				lastCheckAgo: 1260,
				lastError: ''
			}
		}
	},
	{
		name: 'Firmware (Matter device)',
		page: 'settings',
		component: UpdatesWidget,
		tab: 'System',
		props: { matterOta: true },
		api: {
			'/api/v1/ota': {
				version: 12,
				via: 'matter',
				pull: false,
				partition: 'ota_1',
				state: 'downloading',
				lastCheckAgo: 30,
				lastError: ''
			}
		}
	},
	{
		name: 'Firmware (update failed)',
		page: 'settings',
		component: UpdatesWidget,
		tab: 'System',
		props: { canPull: true },
		api: {
			'/api/v1/ota': {
				version: 11,
				config: '3fa9c01b2d44',
				pull: false,
				partition: 'ota_0',
				state: 'failed',
				lastCheck: 0,
				lastError: 'ESP_ERR_OTA_VALIDATE_FAILED'
			}
		}
	},
	{
		name: 'Matter (paired)',
		page: 'settings',
		component: MatterWidget,
		tab: 'Matter',
		api: {
			'/api/v1/matter': {
				commissioned: true,
				fabrics: 2,
				windowOpen: false,
				qr: 'MT:Y.K9042C00KA0648G00',
				manualCode: '34970112332'
			}
		}
	},
	{
		name: 'Matter (not paired)',
		page: 'settings',
		component: MatterWidget,
		tab: 'Matter',
		api: {
			'/api/v1/matter': {
				commissioned: false,
				fabrics: 0,
				windowOpen: true,
				qr: 'MT:Y.K9042C00KA0648G00',
				manualCode: '34970112332'
			}
		}
	}
] satisfies Story[];
