import type { VisiblePage } from '#device-ui/lib/types.ts';

declare global {
	namespace App {
		// With `session` (#sdk/device-ui): what the root layout shows of the page below it.
		interface PageData {
			/** Pages the account sees (logged in). */
			pages?: VisiblePage[];
			/** The one shown now. */
			current?: VisiblePage;
		}
	}
}

export {};
