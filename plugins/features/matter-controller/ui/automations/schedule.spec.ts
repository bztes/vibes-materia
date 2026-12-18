import { describe, expect, it } from 'vitest';
import { EVERY_DAY, WORKDAYS, type Rule, type Trigger } from '../automations';
import { DAY, runs, type HubClock } from './schedule';

// Thursday 14:20:30 hub time.
const NOW = 1_800_000_030;
const clock: HubClock = { minute: 14 * 60 + 20, weekday: 4, now: NOW };
const at = (minute: number, day = 0) => NOW - 30 + (day * 1440 + minute - clock.minute) * 60;

let id = 0;
function rule(trigger: Trigger, more: Partial<Rule> = {}): Rule {
	return {
		id: ++id,
		name: '',
		enabled: true,
		owner: 'admin',
		mine: true,
		active: true,
		trigger,
		actions: [],
		...more
	};
}

describe('runs', () => {
	it('lists the next 24 hours of repeating and one-off automations', () => {
		const morning = rule({ type: 'time', minute: 7 * 60, days: WORKDAYS });
		const evening = rule({ type: 'time', minute: 19 * 60, days: EVERY_DAY });
		const tea = rule({ type: 'once', at: at(15 * 60) });
		const off = rule({ type: 'time', minute: 16 * 60, days: EVERY_DAY }, { enabled: false });
		const list = runs([morning, evening, tea, off], clock, 0, 1440);
		expect(list.map((r) => [r.rule.id, r.day, r.minute])).toEqual([
			[tea.id, 0, 900],
			[evening.id, 0, 1140],
			[morning.id, 1, 420]
		]);
		expect(list[0].in).toBe(40);
	});

	it('skips days the automation is not set for', () => {
		// Thursday; Friday and Saturday are next, only Saturday is set.
		const sat = rule({ type: 'time', minute: 8 * 60, days: 1 << 6 });
		expect(runs([sat], clock, 0, 1440)).toEqual([]);
		expect(runs([sat], clock, 0, 3 * 1440).map((r) => r.day)).toEqual([2]);
	});

	it('gives a past day its runs', () => {
		const morning = rule({ type: 'time', minute: 7 * 60, days: WORKDAYS });
		const midnight = -clock.minute - 1;
		const yesterday = runs([morning], clock, midnight - DAY, midnight);
		expect(yesterday.map((r) => [r.day, r.minute])).toEqual([[-1, 420]]);
		expect(runs([morning], clock, midnight, midnight + DAY).map((r) => r.in)).toEqual([
			420 - clock.minute
		]);
	});
});
