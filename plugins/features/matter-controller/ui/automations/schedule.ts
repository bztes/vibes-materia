/**
 * When timed automations run, on the hub's clock: times are minutes from the hub's "now" (`in`)
 * or hub-local minutes of the day. For the week view (UpcomingView) and the overview's Upcoming row.
 */
import type { Clock, Rule } from '../automations';

export const DAY = 1440;

/** The hub's clock, once it is set. */
export interface HubClock {
	minute: number;
	/** 0: Sunday. */
	weekday: number;
	/** Unix time. */
	now: number;
}

export function hubClock(c?: Clock): HubClock | undefined {
	if (!c?.synced || c.minute === undefined || c.weekday === undefined || c.now === undefined)
		return;
	return { minute: c.minute, weekday: c.weekday, now: c.now };
}

const mod = (n: number, m: number) => ((n % m) + m) % m;

/** Weekday (0: Sunday) `day` days from the hub's today. */
export const weekdayIn = (clock: HubClock, day: number) => mod(clock.weekday + day, 7);

export interface Run {
	rule: Rule;
	/** Minutes from now. */
	in: number;
	/** Hub-local minute of the day. */
	minute: number;
	/** Days from the hub's today: 0 today, 1 tomorrow, -1 yesterday. */
	day: number;
}

/** Runs of the enabled timed automations with `from < in <= to`, soonest first. */
export function runs(rules: Rule[], clock: HubClock, from: number, to: number): Run[] {
	const out: Run[] = [];
	const at = (rule: Rule, inMin: number) => {
		if (inMin > from && inMin <= to)
			out.push({
				rule,
				in: inMin,
				minute: mod(clock.minute + inMin, DAY),
				day: Math.floor((clock.minute + inMin) / DAY)
			});
	};
	for (const rule of rules) {
		const t = rule.trigger;
		if (!rule.enabled) continue;
		if (t.type === 'time') {
			const first = Math.floor((clock.minute + from) / DAY);
			const last = Math.floor((clock.minute + to) / DAY);
			for (let day = first; day <= last; day++)
				if (t.days & (1 << weekdayIn(clock, day))) at(rule, day * DAY + t.minute - clock.minute);
		} else if (t.type === 'once') {
			at(rule, Math.round((t.at - clock.now) / 60));
		}
	}
	return out.sort((a, b) => a.in - b.in || a.rule.id - b.rule.id);
}
