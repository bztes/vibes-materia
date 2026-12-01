/**
 * Devices of a firmware: their settings (`normalizeDevice`), the configuration a device sees
 * (`effectiveConfig`: the firmware's settings plus the device's own), what is written to its
 * configuration partition (`deviceEntries`) and what is read back from it (`boardSettings`).
 * The app keeps none of them: they live on the board only.
 */
import type { PerDeviceField, Settings, SettingValue } from '#sdk';
import { cfgType, nvsNamespace, PLATFORM_KEYS, PLATFORM_NS, type CfgType } from './cfg';
import {
	coerceSetting,
	defaultsOf,
	fieldDefault,
	int,
	isPerDevice,
	resolve,
	type Resolved
} from './engine';
import { KINDS } from './kinds';
import {
	manualPairingCode,
	qrPayload,
	randomDiscriminator,
	randomPasscode,
	validPasscode
} from './matter';
import type { DeviceSettings, FirmwareConfig } from './model';
import type { NvsValue } from './nvs';
import { features, peripherals } from './registry';

/** The plugin scopes of a firmware with their per-device fields. */
export function perDeviceScopes(config: FirmwareConfig) {
	const out: { scope: string; name: string; fields: PerDeviceField[] }[] = [];
	for (const id of Object.keys(config.features)) {
		const def = features.find(id);
		const fields = (def?.fields ?? []).filter(isPerDevice);
		if (def && fields.length) out.push({ scope: `feature:${id}`, name: def.name, fields });
	}
	for (const s of config.peripherals) {
		const fields = (peripherals.find(s.peripheral)?.fields ?? []).filter(isPerDevice);
		if (fields.length) out.push({ scope: `peripheral:${s.uid}`, name: s.name, fields });
	}
	return out;
}

/** The plugin scopes a resolved firmware runs (resolve drops what doesn't fit the kind). */
export function activePerDeviceScopes(r: Resolved) {
	const active = new Set([
		...r.features.map((f) => `feature:${f.def.id}`),
		...r.peripherals.map((s) => `peripheral:${s.instance.uid}`)
	]);
	return perDeviceScopes(r.config).filter(({ scope }) => active.has(scope));
}

/** How often a device checks the app for updates, in minutes. */
export const UPDATE_INTERVAL = { default: 60, min: 5, max: 24 * 60 } as const;

/** A hostname: letters, digits and dashes, not at the start or end. */
export const HOSTNAME = /^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$/;

/** A stored device admin password (`DeviceSettings.uiPasswordHash`). */
export const PASSWORD_HASH = /^pbkdf2-sha256\$\d{1,6}\$[0-9a-f]{32}\$[0-9a-f]{64}$/;
/** What the page gets instead of the hash: only whether there is one. */
export const PASSWORD_SET = 'set';

/**
 * Fill in defaults, coerce types, drop unknown keys. Safe on untrusted input. Every per-device
 * field of the firmware gets a value.
 */
export function normalizeDevice(raw: unknown, firmware: FirmwareConfig): DeviceSettings {
	const input = (raw && typeof raw === 'object' ? raw : {}) as Partial<DeviceSettings>;
	const m = (input.matter ?? {}) as Partial<DeviceSettings['matter']>;
	const u = (input.updates ?? {}) as Partial<DeviceSettings['updates']>;
	const pwHash = String(input.uiPasswordHash ?? '');
	const passcode = int(m.passcode, 0, 1, 99999998);
	const appUrl = String(input.appUrl ?? '').trim();
	const hostname = String(input.hostname ?? '')
		.trim()
		.toLowerCase();

	const rawPlugins = (
		input.plugins && typeof input.plugins === 'object' ? input.plugins : {}
	) as Record<string, Record<string, unknown> | undefined>;
	const ctx = defaultsOf(firmware);
	const plugins: Record<string, Settings> = {};
	for (const { scope, fields } of perDeviceScopes(firmware)) {
		const values = rawPlugins[scope] ?? {};
		plugins[scope] = Object.fromEntries(
			fields.map((f) => [f.key, coerceSetting(f, values[f.key], fieldDefault(f, ctx))])
		);
	}

	return {
		schema: 1,
		matter: {
			discriminator: int(m.discriminator, randomDiscriminator(), 0, 0xfff),
			passcode: validPasscode(passcode) ? passcode : randomPasscode()
		},
		updates: {
			pull: u.pull === undefined ? true : !!u.pull,
			intervalMin: int(
				u.intervalMin,
				UPDATE_INTERVAL.default,
				UPDATE_INTERVAL.min,
				UPDATE_INTERVAL.max
			)
		},
		hostname: HOSTNAME.test(hostname) ? hostname : '',
		appUrl: /^https?:\/\/[^\s]+$/.test(appUrl) ? appUrl.replace(/\/$/, '').slice(0, 120) : '',
		uiPasswordHash: PASSWORD_HASH.test(pwHash) ? pwHash : '',
		plugins
	};
}

/** The firmware as one device sees it: its name, and its values of the per-device fields. */
export function effectiveConfig(
	firmware: FirmwareConfig,
	device: DeviceSettings,
	name: string
): FirmwareConfig {
	const config = structuredClone(firmware);
	config.name = name;
	for (const [id, settings] of Object.entries(config.features))
		Object.assign(settings, device.plugins[`feature:${id}`]);
	for (const s of config.peripherals)
		Object.assign(s.settings, device.plugins[`peripheral:${s.uid}`]);
	return config;
}

export interface CfgEntry {
	ns: string;
	key: string;
	type: CfgType;
	value: SettingValue;
}

/** What only the server knows about a device. */
export interface DeviceIdentity {
	id: string;
	name: string;
	apiToken: string;
	/** The server's public URL, used when the device has no app URL of its own. */
	appUrl: string;
}

/** Everything in a device's configuration partition. */
export function deviceEntries(
	firmware: FirmwareConfig,
	device: DeviceSettings,
	identity: DeviceIdentity
): CfgEntry[] {
	const m = device.matter;
	const platform: Record<keyof typeof PLATFORM_KEYS, SettingValue> = {
		id: identity.id,
		name: identity.name,
		host: device.hostname,
		token: identity.apiToken,
		app_url: device.appUrl || identity.appUrl,
		ui_hash: device.uiPasswordHash,
		pull: device.updates.pull,
		interval: device.updates.intervalMin,
		disc: m.discriminator,
		passcode: m.passcode,
		qr: KINDS[firmware.kind].matterDevice
			? qrPayload(firmware.matter.vendorId, firmware.matter.productId, m.discriminator, m.passcode)
			: '',
		manual: KINDS[firmware.kind].matterDevice
			? manualPairingCode(m.discriminator, m.passcode).replaceAll('-', '')
			: ''
	};
	const entries: CfgEntry[] = Object.entries(platform).map(([key, value]) => ({
		ns: PLATFORM_NS,
		key,
		type: PLATFORM_KEYS[key as keyof typeof PLATFORM_KEYS],
		value
	}));
	for (const { scope, fields } of activePerDeviceScopes(resolve(firmware))) {
		for (const f of fields)
			entries.push({
				ns: nvsNamespace(scope),
				key: f.key,
				type: cfgType(f),
				value: device.plugins[scope][f.key]
			});
	}
	return entries;
}

/**
 * The settings in a board's configuration partition, and whose they are (`id`). Its app URL is
 * empty when it is the server's own (`identity.appUrl`). Missing values get defaults.
 */
export function boardSettings(
	values: NvsValue[],
	firmware: FirmwareConfig,
	defaultAppUrl: string
): { id: string; settings: DeviceSettings } {
	const ns = (name: string) =>
		Object.fromEntries(values.filter((v) => v.ns === name).map((v) => [v.key, v.value]));
	const p = ns(PLATFORM_NS);
	const appUrl = String(p.app_url ?? '');
	const raw = {
		matter: { discriminator: p.disc, passcode: p.passcode },
		updates: { pull: p.pull === undefined ? undefined : !!Number(p.pull), intervalMin: p.interval },
		hostname: p.host,
		appUrl: appUrl.replace(/\/$/, '') === defaultAppUrl.replace(/\/$/, '') ? '' : appUrl,
		uiPasswordHash: p.ui_hash,
		plugins: Object.fromEntries(
			perDeviceScopes(firmware).map(({ scope }) => [scope, ns(nvsNamespace(scope))])
		)
	};
	return { id: String(p.id ?? ''), settings: normalizeDevice(raw, firmware) };
}
