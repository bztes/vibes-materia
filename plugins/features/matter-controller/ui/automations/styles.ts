/** Classes and dial formats shared by the automation dialog's parts. */
import { timeText } from '../automations';

/** A screen's dial (or two) above its choices (`side`), the whole width. */
export const panel = 'grid justify-items-center gap-5';
export const side = 'grid w-full gap-2';
/** A toggle-like button, taller on phones (for a finger); `pad` its horizontal padding. */
export const choice = (on: boolean, pad = 'px-2') =>
	[
		`h-10 sm:h-8 min-w-0 truncate rounded-md ${pad} text-xs font-medium ring-1 transition-colors ring-inset`,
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

/** The overview of a dialog with screens: lines (NavRow) in a list, under a section title. */
export const list =
	'grid divide-y divide-border overflow-hidden rounded-xl border border-border bg-surface';
export const sectionTitle = 'm-0 px-1 text-xs font-semibold tracking-wide text-muted uppercase';
/** An option in a list, tapped to pick it (`on`: picked). */
export const optionRow = (on: boolean) => [
	'flex min-h-12 w-full cursor-pointer items-center gap-3 px-3 py-2 text-left transition-colors disabled:cursor-default disabled:opacity-50',
	on ? 'bg-accent-soft/50' : 'hover:bg-surface-2/60'
];
