/** Classes and dial formats shared by the automation dialog's parts. */
import { timeText } from '../automations';

export const panel = 'flex flex-wrap items-center justify-center gap-x-4 gap-y-3';
export const side = 'grid min-w-48 flex-1 content-center gap-2';
/** A toggle-like button; `pad` its horizontal padding. */
export const choice = (on: boolean, pad = 'px-2') =>
	[
		`h-8 min-w-0 truncate rounded-md ${pad} text-xs font-medium ring-1 transition-colors ring-inset`,
		on
			? 'bg-accent-soft text-accent ring-accent'
			: 'bg-surface text-muted ring-border-strong hover:text-fg'
	].join(' ');
export const withUnit = (unit?: string) => (v: number) =>
	[String(v), unit ?? ''] as [string, string];

/** Dial settings: a time of day, a duration in minutes (spread with their own min, max, label). */
export const clockDial = {
	min: 0,
	max: 1439,
	step: 5,
	turn: 720,
	wrap: 1440,
	label: 'Time',
	bare: true,
	format: (v: number): [string, string] => [timeText(v), '']
};
export const durationDial = {
	step: (v: number) => (v < 60 ? 1 : 5),
	turn: 60,
	format: (v: number): [string, string] => {
		if (!v) return ['now', ''];
		if (v < 60) return [String(v), 'min'];
		const m = v % 60;
		return [`${Math.floor(v / 60)} h`, m ? `${m} min` : ''];
	}
};
export const hint = 'm-0 text-xs text-muted';
