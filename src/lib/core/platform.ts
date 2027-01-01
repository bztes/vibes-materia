/**
 * What every device gets, whatever plugins are enabled: the REST API core (system, identify,
 * reboot), the Matter node with its onboarding data, firmware updates, and its link to the app
 * (`link.ts`): updates from the app or through a hub, a tunnel, a hub's relay – each compiled in
 * only when chosen.
 */
import { ADMIN_CAPABILITY, type ApiRoute, type Contributor } from '#sdk';
import type { BuildInfo } from './assemble';
import { platformCfg } from './cfg';
import { UPDATE_INTERVAL } from './device';
import { deviceSettingsSchema, editableKeys, secretKeys } from './device-settings';
import type { Resolved } from './engine';
import { KINDS } from './kinds';
import { appLink } from './link';
import { MAIN } from './model';

export const PLATFORM_DIR = 'src/lib/core/platform';

/**
 * A hub pulls its own updates from the app (whether it does is its setting `updates.pull`, read at
 * runtime). Matter devices get theirs over Matter from their hub (`matterOta`).
 */
export const canPull = (r: Resolved) => r.config.kind === 'hub' && r.has('ip');

/** A Matter device: updates over Matter (OTA Requestor), from its hub's OTA provider. */
export const matterOta = (r: Resolved) => KINDS[r.config.kind].matterDevice;

/** Hubs keep accounts and groups of their own (with capabilities; devices, scenes and automations are shared with them). */
export const hasAccounts = (r: Resolved) => r.config.kind === 'hub';

export const CORE_API: ApiRoute[] = [
	{
		method: 'GET',
		path: '/api/v1/info',
		summary: 'Device identity and firmware',
		description: 'Public, so tools and the app can find out what is at an address.',
		auth: 'public',
		response: {
			id: '6f1c…',
			name: 'Living room',
			kind: 'device',
			firmware: { version: 12, build: 'a3f9…', idf: 'v5.4.2' },
			chip: 'esp32c6',
			peripherals: [{ uid: 'k3f9a1', peripheral: 'relay', name: 'Lamp', endpoint: 1 }]
		}
	},
	{
		method: 'GET',
		path: '/api/v1/system',
		summary: 'Health: uptime, memory, network',
		auth: 'token',
		response: {
			uptime: 86400,
			resetReason: 'power-on',
			heap: { free: 81234, min: 60211 },
			psram: { free: 2012345 },
			network: { ip: '192.168.1.42', ip6: ['fe80::…'], rssi: -58 }
		}
	},
	{
		method: 'POST',
		path: '/api/v1/system/reboot',
		summary: 'Restart the device',
		auth: 'token',
		response: { ok: true }
	},
	{
		method: 'GET',
		path: '/api/v1/config',
		summary: 'Its settings',
		description:
			'The app (API token) gets all of them – it keeps no copy, it reads them here. Admins of the web interface get the device settings only (plugin settings, hostname, app URL, updates); secrets come back empty, with `set` telling whether there is one.',
		auth: 'token',
		response: {
			values: [
				{ ns: 'espm', key: 'host', value: 'living-room' },
				{ ns: 'f.wifi', key: 'password', value: '', set: true }
			]
		}
	},
	{
		method: 'PUT',
		path: '/api/v1/config',
		summary: 'Replace its settings and restart',
		description: 'Only with the API token. Types as the firmware reads them: str, int, num, bool.',
		auth: 'token',
		params: [
			{
				name: 'values',
				type: 'object',
				description: 'All of them: `[{ns, key, type, value}]`',
				required: true,
				in: 'body'
			}
		],
		response: { ok: true }
	},
	{
		method: 'POST',
		path: '/api/v1/config',
		summary: 'Change some settings and restart',
		description:
			'The others stay. Admins of the web interface only the device settings (as GET returns them), not with an account’s API token.',
		auth: 'token',
		params: [
			{
				name: 'values',
				type: 'object',
				description: 'The changed ones: `[{ns, key, type, value}]`',
				required: true,
				in: 'body'
			}
		],
		response: { ok: true }
	}
];

/** Routes of a Matter device (not of a hub, which is only a controller). */
export const MATTER_DEVICE_API: ApiRoute[] = [
	{
		method: 'POST',
		path: '/api/v1/system/identify',
		summary: 'Blink / beep so you find the device',
		auth: 'token',
		params: [{ name: 'seconds', type: 'number', description: 'Duration, default 10', in: 'body' }],
		response: { ok: true }
	},
	{
		method: 'GET',
		path: '/api/v1/matter',
		summary: 'Commissioning state and pairing codes',
		auth: 'token',
		response: {
			commissioned: true,
			fabrics: 2,
			windowOpen: false,
			qr: 'MT:Y.K9042C00KA0648G00',
			manualCode: '3497-011-2332'
		}
	},
	{
		method: 'POST',
		path: '/api/v1/matter/window',
		summary: 'Open the commissioning window (pair with another controller)',
		auth: 'token',
		params: [{ name: 'seconds', type: 'number', description: 'Default 300', in: 'body' }],
		response: { ok: true }
	},
	{
		method: 'POST',
		path: '/api/v1/matter/factory-reset',
		summary: 'Leave all fabrics and erase Matter data',
		auth: 'token',
		response: { ok: true }
	}
];

const ACCOUNT_EXAMPLE = {
	id: 3,
	name: 'anna',
	admin: false,
	caps: [],
	allCaps: ['devices', 'scenes'],
	groups: [1]
};

/** A login link: the web interface opens it as `#/login/<token>`. */
const LINK_EXAMPLE = { token: '9f2c41d0…', expiresIn: 86400 };

const GROUP_EXAMPLE = { id: 1, name: 'Parents', caps: ['devices', 'scenes'], members: [3] };

const CAPS_PARAM = {
	name: 'caps',
	type: 'object',
	description:
		'Its own capabilities: a list of names – `admin` and those of the hub’s features, e.g. `devices`, `scenes`, `automations`',
	in: 'body'
} as const;

/**
 * Accounts and groups of hubs. Capabilities, an account's own and its groups': `admin` (every
 * capability, the rest of the hub) and the features' (`out.capability()`), e.g. `devices`.
 * Devices, scenes and automations are shared with accounts and groups on themselves.
 */
export const ACCOUNTS_API: ApiRoute[] = [
	{
		method: 'GET',
		path: '/api/v1/auth/accounts',
		summary: 'Accounts and groups of the web interface',
		description:
			'Any account gets the `id` and `name` of every account and group – whom to share with. Admins (`admin` capability) also get: per account `caps` (its own), `allCaps` (with its groups’), `groups` (ids), and `admin` (every capability: full access to everything); per group `caps` and `members` (account ids). Capabilities: `admin` (every capability: accounts and groups, Wi-Fi, Ethernet, Thread, settings, firmware, reboot, factory reset, metrics) and those of the hub’s features, e.g. `devices` (pair devices; full access to all of them), `scenes`, `automations` (full access to all). Names of capabilities a feature that is switched off brought stay with an account and come back with it. The built-in `admin` (password from the app) is id 0.',
		auth: 'token',
		response: {
			accounts: [
				{
					id: 0,
					name: 'admin',
					admin: true,
					caps: ['devices', 'scenes', 'automations', 'admin'],
					builtin: true
				},
				ACCOUNT_EXAMPLE
			],
			groups: [GROUP_EXAMPLE]
		}
	},
	{
		method: 'POST',
		path: '/api/v1/auth/accounts',
		summary: 'Create an account',
		description:
			'Accounts have no password: `login` is the token of a login link for it, as from `/api/v1/auth/links`. Admins only.',
		auth: 'token',
		params: [
			{
				name: 'name',
				type: 'string',
				description: 'Lowercase letters, digits, `.` `_` `-`; up to 23',
				required: true,
				in: 'body'
			},
			CAPS_PARAM,
			{ name: 'groups', type: 'object', description: 'Group ids, e.g. `[1]`', in: 'body' }
		],
		response: { ...ACCOUNT_EXAMPLE, login: LINK_EXAMPLE }
	},
	{
		method: 'PUT',
		path: '/api/v1/auth/accounts/*',
		summary: 'Change an account (`/api/v1/auth/accounts/<id>`)',
		description:
			'Admins only. Fields left out stay. `logout` ends the account’s sessions and its login link, not its API tokens.',
		auth: 'token',
		params: [
			{
				name: 'logout',
				type: 'boolean',
				description: 'Log the account out everywhere',
				in: 'body'
			},
			CAPS_PARAM,
			{ name: 'groups', type: 'object', description: 'Group ids (replaces them)', in: 'body' }
		],
		response: ACCOUNT_EXAMPLE
	},
	{
		method: 'POST',
		path: '/api/v1/auth/links',
		summary: 'Create a login link',
		description:
			'For the own account (another browser; works for 10 minutes) or, as an admin, any other (24 hours). It works once, until the hub restarts at most, and replaces the account’s earlier link. Not for the built-in `admin`, whose password is set in the app.',
		auth: 'token',
		params: [
			{
				name: 'account',
				type: 'number',
				description: 'Account id (default: the own account)',
				in: 'body'
			}
		],
		response: LINK_EXAMPLE
	},
	{
		method: 'POST',
		path: '/api/v1/auth/link',
		summary: 'Log in with a login link',
		description:
			'Uses up the link and answers like `/api/v1/auth/login`, for its account. 410 when it was used already or is too old.',
		auth: 'public',
		params: [
			{
				name: 'token',
				type: 'string',
				description: 'The link’s token',
				required: true,
				in: 'body'
			}
		],
		response: { token: '9f2c41d0…', user: 'anna', admin: false }
	},
	{
		method: 'GET',
		path: '/api/v1/auth/tokens',
		summary: 'API tokens of accounts',
		description: 'The own account’s; admins get everybody’s. The tokens themselves aren’t kept.',
		auth: 'token',
		response: { tokens: [{ id: 1, name: 'Home Assistant', account: 3 }] }
	},
	{
		method: 'POST',
		path: '/api/v1/auth/tokens',
		summary: 'Create an API token for an account',
		description:
			'For the own account or, as an admin, any other. The answer has the token, the only time it is shown. Use it as Bearer token: it has the rights of its account and works until it, or the account, is deleted. It can’t create or delete tokens nor login links itself, nor change accounts, groups or `/api/v1/config`. Up to 8 per account.',
		auth: 'token',
		params: [
			{
				name: 'name',
				type: 'string',
				description: 'What it is for, 1–31 characters',
				required: true,
				in: 'body'
			},
			{
				name: 'account',
				type: 'number',
				description: 'Account id (default: the own account)',
				in: 'body'
			}
		],
		response: { id: 1, name: 'Home Assistant', account: 3, token: 'mat_9f2c41d0…' }
	},
	{
		method: 'DELETE',
		path: '/api/v1/auth/tokens/*',
		summary: 'Delete an API token (`/api/v1/auth/tokens/<id>`)',
		description: 'One of the own account’s; admins may delete any.',
		auth: 'token',
		response: { ok: true }
	},
	{
		method: 'DELETE',
		path: '/api/v1/auth/accounts/*',
		summary: 'Delete an account (`/api/v1/auth/accounts/<id>`)',
		description:
			'Admins only. What it owns stays (its automations stop until they get another owner); what was shared with it is dropped.',
		auth: 'token',
		response: { ok: true }
	},
	{
		method: 'POST',
		path: '/api/v1/auth/groups',
		summary: 'Create a group',
		description:
			'Members get what is shared with the group (`g<id>`) and its capabilities. Admins only. Up to 8 groups.',
		auth: 'token',
		params: [
			{ name: 'name', type: 'string', description: '1–23 characters', required: true, in: 'body' },
			{ ...CAPS_PARAM, description: 'Capabilities of its members: a list of their names' },
			{ name: 'members', type: 'object', description: 'Account ids, e.g. `[3, 4]`', in: 'body' }
		],
		response: GROUP_EXAMPLE
	},
	{
		method: 'PUT',
		path: '/api/v1/auth/groups/*',
		summary: 'Change a group (`/api/v1/auth/groups/<id>`)',
		description: 'Admins only. Fields left out stay; `members` replaces them.',
		auth: 'token',
		params: [
			{ name: 'name', type: 'string', description: '1–23 characters', in: 'body' },
			{ ...CAPS_PARAM, description: 'Capabilities of its members: a list of their names' },
			{ name: 'members', type: 'object', description: 'Account ids', in: 'body' }
		],
		response: GROUP_EXAMPLE
	},
	{
		method: 'DELETE',
		path: '/api/v1/auth/groups/*',
		summary: 'Delete a group (`/api/v1/auth/groups/<id>`)',
		description: 'Admins only. Its members stay; what was shared with the group is dropped.',
		auth: 'token',
		response: { ok: true }
	}
];

const OTA_STATUS: ApiRoute = {
	method: 'GET',
	path: '/api/v1/ota',
	summary: 'Running firmware and update state',
	auth: 'token',
	response: {
		version: 12,
		pull: false,
		partition: 'ota_0',
		state: 'idle',
		lastCheck: 1730700000,
		lastCheckAgo: 420,
		lastError: ''
	}
};

const METRICS: ApiRoute = {
	method: 'GET',
	path: '/api/v1/metrics',
	summary: 'Current measurements of all peripherals',
	description:
		'Every value a peripheral publishes (`espm_metric_set`), e.g. for Prometheus-style scraping or OpenTelemetry.',
	auth: 'token',
	response: {
		metrics: [
			{ name: 'temperature', labels: 'sensor=k3f9a1', unit: 'Cel', value: 21.4, kind: 'gauge' }
		]
	}
};

const UPDATE_CHECK: ApiRoute = {
	method: 'POST',
	path: '/api/v1/ota/check',
	summary: 'Check for an update now',
	description:
		'A Matter device asks its hub’s OTA provider right away instead of at its next daily query; a hub asks the app. Called by the app after releasing a build. 409 when the device doesn’t take updates now.',
	auth: 'token',
	response: { ok: true }
};

const TUNNEL_STATUS: ApiRoute = {
	method: 'GET',
	path: '/api/v1/tunnel',
	summary: 'Tunnel to the app',
	description:
		'Whether the device’s tunnel to the app is up; the app passes requests for its address on through it.',
	auth: 'token',
	response: {
		connected: true,
		since: 1793880000,
		connects: 3,
		requests: 120,
		failures: 0,
		lastError: ''
	}
};

const RELAY_API: ApiRoute[] = [
	{
		method: 'POST',
		path: '/api/v1/relay/devices/*',
		summary: 'Report of a device (forwarded to the app)',
		auth: 'public'
	},
	{
		method: 'GET',
		path: '/api/v1/relay/forward/*',
		summary: 'A request of the app for a device (`/api/v1/relay/forward/<id>/<path>`)',
		description:
			'Passed on to `<path>` of the device, also as POST, PUT and DELETE. The hub learns a device’s address from its reports through the relay (421 until then). The device’s own token is passed on – the hub adds no authority of its own.',
		auth: 'public'
	},
	{
		method: 'GET',
		path: '/api/v1/relay',
		summary: 'Relay statistics',
		auth: 'token',
		response: { requests: 42, forwards: 17, lastDevice: '6f1c…', lastError: '' }
	}
];

/** The mDNS component instead of Matter's minimal mDNS: announcing or finding the hub's relay. */
const MDNS = {
	CONFIG_USE_MINIMAL_MDNS: false,
	CONFIG_MDNS_MULTIPLE_INSTANCE: true
};

export function platform(r: Resolved, out: Contributor, build?: BuildInfo) {
	const config = r.config;
	const http = r.has('ip');
	const pull = canPull(r);
	const link = appLink(r);
	// A Matter device also takes its updates over Matter.
	const matterDevice = matterOta(r);
	const settingsSchema = deviceSettingsSchema(r, { pull });
	out.capability(ADMIN_CAPABILITY);

	for (const slot of r.slots) {
		const fw = out.firmware(slot.id);
		fw.define({
			ESPM_DEVICE_KIND: config.kind,
			ESPM_SLOT: slot.id,
			ESPM_FW_VERSION: build?.version ?? 1,
			ESPM_BUILD_ID: build?.buildId ?? 'local'
		});
		if (slot.framework !== 'esp-matter') continue;

		// Everything of the device comes from its configuration partition (espm_cfg.cpp).
		fw.source(
			'espm.h',
			'espm_energy.h',
			'espm_cfg.h',
			'espm_cfg.cpp',
			'espm_matter.cpp',
			'espm_ota.cpp',
			'espm_time.cpp'
		)
			.include('"espm.h"')
			.partition('espm_cfg', 'data', 'nvs', 16)
			.define({
				ESPM_DEVICE_ID: platformCfg('id', ''),
				ESPM_DEVICE_NAME: platformCfg('name', config.name),
				ESPM_API_TOKEN: platformCfg('token', ''),
				ESPM_APP_URL: platformCfg('app_url', ''),
				ESPM_UI_PW_HASH: platformCfg('ui_hash', ''),
				ESPM_MATTER_VENDOR_ID: config.matter.vendorId,
				ESPM_MATTER_PRODUCT_ID: config.matter.productId,
				// Without a configuration: the CHIP test device's codes.
				ESPM_MATTER_DISCRIMINATOR: platformCfg('disc', 3840),
				ESPM_MATTER_PASSCODE: platformCfg('passcode', 20202021),
				ESPM_MATTER_QR: platformCfg('qr', ''),
				ESPM_MATTER_MANUAL_CODE: platformCfg('manual', ''),
				ESPM_MATTER_SERVER: matterDevice,
				ESPM_HTTP: http,
				// Accounts and groups with capabilities, and sharing, managed on the hub itself (espm_users.cpp).
				ESPM_USERS: http && hasAccounts(r),
				// A hub pulls its own updates (and switches that on or off); Matter devices get theirs
				// over Matter. Both report what they run.
				ESPM_UPDATE_PULL: pull,
				ESPM_MATTER_OTA: matterDevice,
				// Uses a hub (updates or access): finds it on Thread or the LAN, reports through it.
				ESPM_VIA_HUB: link.viaHub,
				ESPM_HUB_OVER_THREAD: !r.has('uplink'),
				ESPM_UPDATE_PULL_ON: platformCfg('pull', true),
				ESPM_UPDATE_INTERVAL_MIN: platformCfg('interval', UPDATE_INTERVAL.default),
				// Boards this one flashes over a wire (wiredSlots).
				ESPM_SLOTFLASH: false,
				// What the web interface may read and change in /api/v1/config, and what it gets masked.
				ESPM_CFG_EDITABLE: editableKeys(settingsSchema),
				ESPM_CFG_SECRETS: secretKeys(settingsSchema)
			})
			.sdkconfig(
				matterDevice
					? {
							CONFIG_ESP_MATTER_ENABLE_DATA_MODEL: true,
							CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER: true
						}
					: // Only a controller: no Matter server, no data model (needed for the commissioner).
						{ CONFIG_ESP_MATTER_ENABLE_MATTER_SERVER: false }
			)
			.sdkconfig({
				CONFIG_BT_ENABLED: true,
				CONFIG_BT_NIMBLE_ENABLED: true,
				CONFIG_ENABLE_CHIPOBLE: true,
				CONFIG_USE_MINIMAL_MDNS: true,
				CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP: pull,
				// The app may be reached over HTTPS (each device has its own app URL).
				CONFIG_MBEDTLS_CERTIFICATE_BUNDLE: true
			})
			.sdkconfig(
				matterDevice
					? {
							// Its hub is its default OTA provider; the build also makes the Matter OTA image.
							CONFIG_ENABLE_OTA_REQUESTOR: true,
							CONFIG_CHIP_OTA_IMAGE_BUILD: true
						}
					: {}
			)
			.init('early', 'espm_cfg_init();')
			.init('matter', 'espm_matter_init();')
			.init('started', 'espm_ota_init();')
			.init('started', 'espm_metrics_init();');
		fw.source('espm_metrics.cpp');
		if (link.viaHub) fw.sdkconfig(r.has('uplink') ? MDNS : { CONFIG_OPENTHREAD_DNS_CLIENT: true });
		if (link.viaHub && r.has('uplink')) fw.component('espressif/mdns', '^1.8.0');
		if (http) {
			fw.source('espm_http.cpp', 'espm_system.cpp', 'espm_users.cpp', 'espm_tokens.cpp')
				.sdkconfig({
					CONFIG_HTTPD_MAX_URI_LEN: 512,
					CONFIG_HTTPD_MAX_REQ_HDR_LEN: 1024,
					// The default 10 sockets are all taken by the HTTP server (up to 7 sessions + 2)
					// plus the tunnel, its loopback requests and the exporters: "accept (23)".
					CONFIG_LWIP_MAX_SOCKETS: 16
				})
				.init('early', 'espm_http_init();')
				.init('late', 'espm_http_start();');
			if (link.access === 'tunnel')
				fw.source('espm_tunnel.cpp', 'espm_tunnel.h')
					.include('"espm_tunnel.h"')
					.component('espressif/esp_websocket_client', '^1.4.0')
					.sdkconfig({ CONFIG_LWIP_NETIF_LOOPBACK: true })
					.init('started', 'espm_tunnel_init();')
					.init('network', 'espm_tunnel_start();');
			if (link.relay)
				fw.source('espm_hubrelay.cpp', 'espm_hubrelay.h')
					.include('"espm_hubrelay.h"')
					.component('espressif/mdns', '^1.8.0')
					.sdkconfig(MDNS)
					.init('network', 'espm_hubrelay_start();');
		}
		// Two app partitions for updates.
		fw.define({ ESPM_OTA_SLOTS: true });
	}
	wiredSlots(r, out, http);

	if (r.has('ip')) out.api(...CORE_API, ...(matterDevice ? MATTER_DEVICE_API : []));
	if (http) out.api(OTA_STATUS);
	if ((pull || matterDevice) && http) out.api(UPDATE_CHECK);
	if (http) out.api(METRICS);
	if (http && link.access === 'tunnel') out.api(TUNNEL_STATUS);
	if (http && link.relay) out.api(...RELAY_API);

	// System and update widgets, on the settings page (when a feature provides one).
	out.ui(
		{
			page: 'settings',
			file: 'SettingsWidget.svelte',
			title: 'Device settings',
			tab: 'Settings',
			order: 1,
			plain: true,
			props: { groups: settingsSchema }
		},
		{
			page: 'settings',
			file: 'SystemWidget.svelte',
			title: 'System',
			tab: 'System',
			order: 90,
			props: { identify: matterDevice }
		},
		{
			page: 'settings',
			file: 'UpdatesWidget.svelte',
			title: 'Firmware',
			tab: 'System',
			order: 91,
			props: { canPull: pull, matterOta: matterDevice }
		}
	);
	if (link.relay)
		out.ui({
			page: 'settings',
			file: 'RelayWidget.svelte',
			title: 'Hub relay',
			tab: 'System',
			order: 60,
			access: 'admin'
		});
	if (matterDevice)
		out.ui({
			page: 'settings',
			file: 'MatterWidget.svelte',
			title: 'Matter pairing',
			tab: 'Matter',
			order: 5,
			access: 'admin'
		});

	const first = r.slots.filter((s) => s.id !== MAIN && s.flashFirst);
	if (first.length)
		out.note(`Flash ${first.map((s) => s.name).join(', ')} first, then the main board.`);
	const wired = r.slots.filter((s) => s.wired);
	if (wired.length)
		out.note(
			`${wired.map((s) => s.name).join(', ')}: flash over USB once – after that the main board's firmware carries ${wired.length > 1 ? 'theirs' : 'its'} and flashes ${wired.length > 1 ? 'them' : 'it'} over the wires when it changes.`
		);
}

const SLOTS_STATUS: ApiRoute = {
	method: 'GET',
	path: '/api/v1/slots',
	summary: 'Boards the main board flashes over a wire',
	description:
		'Per board: the version the main board installed on it (0: unknown, e.g. flashed over USB) and how the last flash at boot went (`idle`, `flashing`, `failed`: see `error`).',
	auth: 'token',
	response: {
		slots: [
			{
				id: 'radio',
				name: 'Thread radio (RCP)',
				chip: 'esp32h2',
				version: 12,
				state: 'idle',
				progress: 0,
				error: ''
			}
		]
	}
};

/**
 * Slots the main board flashes (`SlotDef.flashOverWire`). The main board's firmware embeds their
 * apps (the build makes them first) and flashes one at boot when it changed. The slot is flashed
 * in its ROM download mode, entered when the main board pulls the trigger line low. Plugins wait
 * (`espm_slot_wait`) before using the wires.
 */
function wiredSlots(r: Resolved, out: Contributor, http: boolean) {
	const wired = r.slots.filter((s) => s.wired && s.chip.rom);
	if (!wired.length) return;
	out
		.firmware(MAIN)
		.source('espm_slotflash.h', 'espm_slotflash.cpp')
		.include('"espm_slotflash.h"')
		.define({ ESPM_SLOTFLASH: true })
		.init('started', 'espm_slotflash_start();');
	for (const slot of wired) {
		const pins = slot.wired!;
		out
			.firmware(slot.id)
			.source('espm_slotboot.h', 'espm_slotboot.c')
			.include('"espm_slotboot.h"')
			.define({ ESPM_SLOTBOOT_TRIGGER: pins.slotTrigger })
			.init('early', 'espm_slotboot_start();');
		out.wire({
			from: { node: 'slot:main', pin: `gpio:${pins.hostTrigger}` },
			to: { node: `slot:${slot.id}`, pin: `gpio:${pins.slotTrigger}` },
			label: 'Update trigger (main board flashes the board)',
			color: '#a855f7'
		});
	}
	if (http) out.api(SLOTS_STATUS);
}
