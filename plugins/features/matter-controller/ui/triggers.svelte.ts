/**
 * What starts an automation, one form per kind: the picks of its editor (TimeTrigger, OnceTrigger,
 * ButtonTrigger, SensorTrigger) and the trigger they make, `value` (none while incomplete).
 */
import {
	EVERY_DAY,
	fromLocal,
	localParts,
	splitKey,
	type Gesture,
	type Trigger,
	type TriggerBody
} from './automations';
import type { Lists } from './describe';
import { STATE_THRESHOLD, watchesFor, type Cmp } from './watches';

export class TimeForm {
	minute = $state(7 * 60);
	days = $state(EVERY_DAY);
	readonly value: TriggerBody | undefined = $derived(
		this.days ? { type: 'time', minute: this.minute, days: this.days } : undefined
	);

	constructor(t?: Trigger) {
		if (t?.type === 'time') ({ minute: this.minute, days: this.days } = t);
	}
}

/** In some minutes (sent as a countdown) or at a date and time in the browser's time zone. */
export class OnceForm {
	mode = $state<'in' | 'at'>('in');
	inMinutes = $state(15);
	/** `YYYY-MM-DD`. */
	atDay = $state('');
	atMinute = $state(0);
	readonly atUnix = $derived(this.atDay ? fromLocal(this.atDay, this.atMinute) : 0);
	readonly value: TriggerBody | undefined = $derived(
		this.mode === 'in'
			? this.inMinutes >= 1
				? { type: 'once', in: this.inMinutes }
				: undefined
			: this.atUnix > Date.now() / 1000
				? { type: 'once', at: this.atUnix }
				: undefined
	);

	constructor(t?: Trigger) {
		const future = t?.type === 'once' && t.at > Date.now() / 1000;
		// Its time, or the next full hour plus one.
		const at = localParts(future ? t.at : Math.ceil(Date.now() / 3600000) * 3600 + 3600);
		this.mode = t?.type === 'once' ? 'at' : 'in';
		this.atDay = at.day;
		this.atMinute = at.minute;
	}
}

const MULTI_PRESS = 0x10;

export class ButtonForm {
	button = $state('');
	picked = $state<Gesture>('press');
	readonly #lists: () => Lists;
	/** The button can't tell a double press. */
	readonly noDouble = $derived.by(() => {
		const b = this.#lists().buttons.find((x) => x.key === this.button);
		const features = b?.ep.switchFeatures ?? 0;
		return features !== 0 && !(features & MULTI_PRESS);
	});
	/** The picked gesture, or a press when the button can't do a double press. */
	readonly gesture = $derived<Gesture>(
		this.noDouble && this.picked === 'double' ? 'press' : this.picked
	);
	readonly value: TriggerBody | undefined = $derived.by(() => {
		if (!this.button) return undefined;
		const [node, endpoint] = splitKey(this.button);
		return { type: 'button', node, endpoint, gesture: this.gesture };
	});

	constructor(t: Trigger | undefined, lists: () => Lists) {
		this.#lists = lists;
		if (t?.type === 'button') {
			this.button = `${t.node}:${t.endpoint}`;
			this.picked = t.gesture;
		}
	}
}

/** A value of a sensor crossing a limit (or a state it changes to), held for some minutes. */
export class SensorForm {
	sensor = $state('');
	pickedWatch = $state('');
	cmp = $state<Cmp>('below');
	/** Undefined: the watch's suggestion. */
	pickedThreshold = $state<number>();
	forMinutes = $state(0);
	readonly #lists: () => Lists;
	readonly ep = $derived.by(() => this.#lists().sensors.find((s) => s.key === this.sensor)?.ep);
	readonly watches = $derived(this.ep ? watchesFor(this.ep) : []);
	/** The picked value, or the sensor's first one. */
	readonly watch = $derived(
		this.watches.find((w) => w.key === this.pickedWatch) ?? this.watches[0]
	);
	readonly states = $derived(
		this.watch?.kind === 'state' && this.ep ? this.watch.states(this.ep) : []
	);
	readonly threshold = $derived(
		this.watch?.kind === 'number' ? (this.pickedThreshold ?? this.watch.initial) : STATE_THRESHOLD
	);
	readonly value: TriggerBody | undefined = $derived.by(() => {
		const w = this.watch;
		if (!w || !Number.isFinite(this.threshold)) return undefined;
		const [node, endpoint] = splitKey(this.sensor);
		return {
			type: 'value',
			node,
			endpoint,
			key: w.key,
			[this.cmp]: this.threshold,
			hysteresis: w.kind === 'number' ? w.hysteresis : 0,
			for: this.forMinutes * 60
		};
	});

	constructor(t: Trigger | undefined, lists: () => Lists) {
		this.#lists = lists;
		if (t?.type !== 'value') return;
		this.sensor = `${t.node}:${t.endpoint}`;
		this.pickedWatch = t.key;
		this.cmp = t.above !== undefined ? 'above' : 'below';
		this.pickedThreshold = t.below ?? t.above;
		this.forMinutes = Math.round((t.for ?? 0) / 60);
	}

	/** Another sensor or value: start from its suggestion. */
	pickSensor(key: string) {
		this.sensor = key;
		this.pickedWatch = '';
		this.pickedThreshold = undefined;
	}
	pickWatch(key: string) {
		this.pickedWatch = key;
		this.pickedThreshold = undefined;
	}
}
