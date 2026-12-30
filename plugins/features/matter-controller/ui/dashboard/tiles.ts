/**
 * Dashboard tiles: a device as its icon, name and state – no controls, the state also told by the
 * tile's look. Its size follows what there is to show; the controls are a tap away (ControlsDialog).
 */
import {
	booleanState,
	deviceKind,
	readingsOf,
	splitEndpoints,
	summary,
	type DeviceKind
} from '../clusters';
import { kelvin } from '../actions';
import { levelToPercent } from '../automations';
import { CLUSTER, hasCluster, typeName, type Endpoint, type Node } from '../matter';

/** S 1×1, M 2×1 grid cells. */
export type TileSize = 's' | 'm';

/** How the tile looks: the device's state at a glance. */
export type TileTone =
	/** Switched off: flat and grey. */
	| 'off'
	/** On, or a sensor with nothing to report: lifted. */
	| 'on'
	/** On, in the accent: running, occupied. */
	| 'active'
	/** A light: tinted with its colour. */
	| 'light'
	| 'heat'
	| 'cool'
	/** Needs a look: unlocked, a door open. */
	| 'warn'
	/** A leak. */
	| 'alarm'
	| 'offline';

export interface Tile {
	size: TileSize;
	tone: TileTone;
	/** What the device is: names the icon. */
	kind: DeviceKind;
	/** With one: a tap on the icon switches it. */
	toggle?: Endpoint;
	/** The text under the name. */
	status: string;
	/** 0–100: brightness, how far open, fan speed, drawn along the bottom edge. */
	bar?: number;
	/** CSS colour of a light that is on. */
	color?: string;
	/** A device of several things, like a fan with a light: one entry each. */
	parts?: { ep: Endpoint; label: string; on: boolean }[];
	/** Thermostat M tile: the room temperature, large. */
	big?: string;
}

const TOGGLE_KINDS = new Set(['light', 'plug', 'fan']);

/** Names of the endpoints of one card: "Fan", "Dimmable Light" … */
export function partLabels(endpoints: Endpoint[]) {
	const seen: Record<string, number> = {};
	return endpoints.map((ep) => {
		const name = typeName(ep).replace(/^On\/Off /, '') || 'Channel';
		seen[name] = (seen[name] ?? 0) + 1;
		return seen[name] > 1 ? `${name} ${seen[name]}` : name;
	});
}

/**
 * A light's colour from its colour temperature: amber when warm, near white in between, a pale
 * blue when cool. Without one, warm white.
 */
export function bulbColor(ep: Endpoint): string {
	const k = ep.colorTemperature ? kelvin(ep.colorTemperature) : 2700;
	const t = Math.min(1, Math.max(0, (k - 2200) / (6500 - 2200)));
	const [c, h] = t < 0.5 ? [0.14 - 0.22 * t, 75] : [0.03 + 0.08 * (t - 0.5), 240];
	return `oklch(0.83 ${c.toFixed(3)} ${h})`;
}

/** Readings of sensor endpoints, short: "21.4 °C · 48 %". */
function readings(endpoints: Endpoint[]) {
	return endpoints
		.flatMap((ep) =>
			readingsOf(ep).map((r) => {
				const v = r.value(ep);
				return v == null ? undefined : r.unit ? `${v} ${r.unit}` : v;
			})
		)
		.filter(Boolean)
		.slice(0, 3)
		.join(' · ');
}

const leak = (ep: Endpoint) => booleanState(ep) === 'Leak';
const open = (ep: Endpoint) => booleanState(ep) === 'Open';
const unlocked = (ep: Endpoint) => ep.lockState === 2 || ep.lockState === 3;
const thermostatOff = (ep: Endpoint) => ep.systemMode === 0 || ep.on === false;

function tone(eps: Endpoint[], main: Endpoint, kind: DeviceKind): TileTone {
	if (eps.some(leak)) return 'alarm';
	if (eps.some((ep) => open(ep) || unlocked(ep))) return 'warn';
	if (hasCluster(main, CLUSTER.thermostat)) {
		if (thermostatOff(main)) return 'off';
		return main.systemMode === 3 ? 'cool' : main.systemMode === 4 ? 'heat' : 'active';
	}
	const switches = eps.filter((ep) => ep.on != null);
	if (switches.length) {
		if (!switches.some((ep) => ep.on)) return 'off';
		return kind === 'light' && switches.length === 1 ? 'light' : 'active';
	}
	if (main.fanMode != null) return main.fanMode === 0 ? 'off' : 'active';
	if (main.closedPercent != null) return main.closedPercent >= 100 ? 'off' : 'active';
	if (eps.some((ep) => ep.occupied)) return 'active';
	return 'on';
}

function bar(ep: Endpoint): number | undefined {
	if (ep.on && ep.level != null && hasCluster(ep, CLUSTER.levelControl))
		return levelToPercent(ep.level);
	if (ep.closedPercent != null) return 100 - Math.round(ep.closedPercent);
	if (ep.fanMode != null && ep.fanMode >= 1 && ep.fanMode <= 3) return (ep.fanMode / 3) * 100;
	return undefined;
}

/** W of a device: its meter's, else what its endpoints measure themselves. */
function totalPower(ctrl: Endpoint[], sensors: Endpoint[]) {
	const meters = sensors.filter((ep) => ep.power != null);
	return (meters.length ? meters : ctrl).reduce((sum, ep) => sum + (ep.power ?? 0), 0);
}

/** What the tile of a card (`cardsOf`) shows; `undefined` for one with nothing for the dashboard. */
export function tile(node: Node, mayRun: (ep: Endpoint) => boolean): Tile | undefined {
	const { ctrl, sensors } = splitEndpoints(node);
	const eps = [...ctrl, ...sensors];
	if (!eps.length) return undefined;
	const main = eps[0];
	const kind = deviceKind(main);
	const online = node.state === 'online';

	const thermostat = ctrl.length === 1 && hasCluster(main, CLUSTER.thermostat);
	const size: TileSize = ctrl.length > 1 || thermostat ? 'm' : 's';
	const t: Tile = { size, tone: tone(eps, main, kind), kind, status: '' };

	if (!online) {
		t.tone = 'offline';
		t.status = node.state === 'connecting' ? 'Connecting…' : 'Offline';
		return t;
	}

	if (ctrl.length > 1) {
		const labels = partLabels(ctrl);
		t.parts = ctrl.map((ep, i) => ({ ep, label: labels[i], on: !!ep.on }));
		const switches = ctrl.filter((ep) => ep.on != null);
		const on = switches.filter((ep) => ep.on).length;
		const power = totalPower(ctrl, sensors);
		t.status = [
			switches.length ? (on ? `${on} of ${switches.length} on` : 'All off') : '',
			power ? `${Math.round(power)} W` : ''
		]
			.filter(Boolean)
			.join(' · ');
	} else if (thermostat) {
		const s = main.systemMode;
		const target = s === 3 ? main.coolingSetpoint : main.heatingSetpoint;
		t.big = main.localTemperature != null ? `${main.localTemperature.toFixed(1)} °C` : undefined;
		t.status = thermostatOff(main)
			? 'Off'
			: target != null
				? `${s === 3 ? 'Cooling' : 'Heating'} to ${target} °C`
				: 'On';
	} else if (ctrl.length) {
		t.bar = bar(main);
		// A plug's meter on an endpoint of its own reads like one in the plug: "On · 45 W".
		const meter = kind === 'plug' ? sensors.find((ep) => ep.power != null) : undefined;
		// A light's tile is tinted and filled: the brightness alone says enough.
		const s =
			t.tone === 'light' && t.bar != null
				? `${t.bar} %`
				: summary(main, main.power ?? meter?.power);
		t.status = [s, readings(sensors.filter((ep) => ep !== meter))].filter(Boolean).join(' · ');
	} else {
		t.status = readings(eps);
	}
	t.status ||= typeName(main) || 'Ready';

	if (t.tone === 'light') t.color = bulbColor(main);
	if (
		ctrl.length === 1 &&
		hasCluster(main, CLUSTER.onOff) &&
		TOGGLE_KINDS.has(kind) &&
		mayRun(main)
	)
		t.toggle = main;
	return t;
}
