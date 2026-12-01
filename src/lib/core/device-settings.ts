/**
 * Device settings editable in the device's own web interface (`/api/v1/config`): the per-device
 * fields of the plugins it runs, and a few of the platform's values. What the app alone manages –
 * identity, API token, password hash, pairing codes – stays out.
 */
import type { PerDeviceField, SettingValue } from '#sdk';
import { cfgType, nvsNamespace, PLATFORM_NS, type CfgType } from './cfg';
import { activePerDeviceScopes, HOSTNAME, UPDATE_INTERVAL } from './device';
import { defaultsOf, fieldDefault, type Resolved } from './engine';

/** A field as the device web interface renders it (plain JSON: no functions, no RegExp). */
export interface UiField {
	key: string;
	label: string;
	help?: string;
	type: 'text' | 'number' | 'boolean' | 'select';
	/** How the firmware stores it. */
	cfg: CfgType;
	default: SettingValue;
	advanced?: boolean;
	secret?: boolean;
	maxLength?: number;
	placeholder?: string;
	pattern?: { source: string; flags: string; message: string };
	min?: number;
	max?: number;
	step?: number;
	unit?: string;
	integer?: boolean;
	options?: { value: string; label: string }[];
}

/** Where a group goes on the page, as in the studio's device settings. */
export type UiSection = 'Device' | 'Features' | 'App link';

/** One card of settings. */
export interface UiGroup {
	/** NVS namespace (several groups may share one). */
	ns: string;
	name: string;
	description?: string;
	section: UiSection;
	fields: UiField[];
}

function uiField(f: PerDeviceField, fallback: SettingValue): UiField {
	const base = {
		key: f.key,
		label: f.label,
		help: f.help,
		cfg: cfgType(f),
		default: fallback,
		advanced: f.advanced
	};
	switch (f.type) {
		case 'text':
			return {
				...base,
				type: 'text',
				secret: f.secret,
				maxLength: f.maxLength,
				placeholder: f.placeholder,
				pattern: f.pattern && {
					source: f.pattern.regex.source,
					flags: f.pattern.regex.flags,
					message: f.pattern.message
				}
			};
		case 'number':
			return {
				...base,
				type: 'number',
				min: f.min,
				max: f.max,
				step: f.step,
				unit: f.unit,
				integer: f.integer
			};
		case 'boolean':
			return { ...base, type: 'boolean' };
		case 'select':
			return { ...base, type: 'select', options: f.options };
	}
}

/** The groups of editable settings of a firmware, in the order the app shows them. */
export function deviceSettingsSchema(r: Resolved, opts: { pull: boolean }): UiGroup[] {
	const ctx = defaultsOf(r.config);
	const host: UiField = {
		key: 'host',
		label: 'Hostname',
		help: 'On the network (Wi-Fi, Ethernet, mDNS). Empty: derived from the device name.',
		type: 'text',
		cfg: 'str',
		default: '',
		maxLength: 32,
		pattern: {
			source: HOSTNAME.source,
			flags: HOSTNAME.flags,
			message: 'Lowercase letters, digits and dashes.'
		}
	};
	const appUrl: UiField = {
		key: 'app_url',
		label: 'App URL',
		help: 'Where the device reaches the app.',
		type: 'text',
		cfg: 'str',
		default: '',
		maxLength: 120
	};
	const updates: UiField[] = [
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
			default: UPDATE_INTERVAL.default,
			min: UPDATE_INTERVAL.min,
			max: UPDATE_INTERVAL.max,
			integer: true,
			unit: 'min'
		}
	];
	const groups: UiGroup[] = [
		{ ns: PLATFORM_NS, name: 'Network', section: 'Device', fields: [host] },
		...activePerDeviceScopes(r).map(({ scope, name, fields }) => ({
			ns: nvsNamespace(scope),
			name,
			section: 'Features' as const,
			fields: fields.map((f) => uiField(f, fieldDefault(f, ctx)))
		})),
		{ ns: PLATFORM_NS, name: 'App URL', section: 'App link', fields: [appUrl] }
	];
	if (opts.pull)
		groups.push({
			ns: PLATFORM_NS,
			name: 'Updates',
			description: 'New firmware after the first USB flash.',
			section: 'App link',
			fields: updates
		});
	return groups;
}

/** `;ns/key;` of the fields matching `keep`: lists the firmware looks keys up in. */
function keyList(groups: UiGroup[], keep: (f: UiField) => boolean = () => true): string {
	return groups.flatMap((g) => g.fields.filter(keep).map((f) => `;${g.ns}/${f.key};`)).join('');
}

/** Every secret field: the firmware masks them when reading. */
export const secretKeys = (groups: UiGroup[]) => keyList(groups, (f) => !!f.secret);

/** Every field: what web interface admins may read and change. */
export const editableKeys = (groups: UiGroup[]) => keyList(groups);
