import type { Attachment } from 'svelte/attachments';

const HOLD_MS = 500;
/** Further than this (px) and the finger is scrolling, not holding. */
const SLOP = 10;
/** Controls inside the held element keep their own presses: a slider held still is no hold. */
const CONTROLS = 'button, input, select, textarea, a, [role="slider"], [role="switch"]';

/**
 * `{@attach hold(fn)}`: a press held for half a second, a right-click (also how Android reports a
 * long-press) or Shift+Enter calls `fn`. The click that ends a hold is swallowed, so it doesn't
 * also do what a tap does. Presses on a control inside the element are left to that control.
 */
export function hold(fn: () => void): Attachment<HTMLElement> {
	return (el) => {
		let timer: ReturnType<typeof setTimeout> | undefined;
		let start = { x: 0, y: 0 };
		let held = false;

		/** On the element itself or plain content in it, not on a control within. */
		const own = (e: Event) => {
			const hit = (e.target as Element | null)?.closest(CONTROLS);
			return !hit || hit === el || !el.contains(hit);
		};

		const cancel = () => {
			clearTimeout(timer);
			timer = undefined;
		};
		const fire = () => {
			cancel();
			held = true;
			fn();
		};
		const down = (e: PointerEvent) => {
			if (e.button !== 0 || !own(e)) return;
			held = false;
			start = { x: e.clientX, y: e.clientY };
			timer = setTimeout(fire, HOLD_MS);
		};
		const move = (e: PointerEvent) => {
			if (timer && Math.hypot(e.clientX - start.x, e.clientY - start.y) > SLOP) cancel();
		};
		const click = (e: MouseEvent) => {
			if (!held) return;
			held = false;
			e.preventDefault();
			e.stopPropagation();
		};
		const menu = (e: MouseEvent) => {
			if (!own(e)) return;
			e.preventDefault();
			if (!held) fire();
		};
		const key = (e: KeyboardEvent) => {
			if (e.key !== 'Enter' || !e.shiftKey || !own(e)) return;
			e.preventDefault();
			fn();
		};

		const ac = new AbortController();
		const signal = ac.signal;
		el.addEventListener('pointerdown', down, { signal });
		el.addEventListener('pointermove', move, { signal });
		el.addEventListener('pointerup', cancel, { signal });
		el.addEventListener('pointercancel', cancel, { signal });
		el.addEventListener('pointerleave', cancel, { signal });
		el.addEventListener('click', click, { capture: true, signal });
		el.addEventListener('contextmenu', menu, { signal });
		el.addEventListener('keydown', key, { signal });
		return () => {
			cancel();
			ac.abort();
		};
	};
}
