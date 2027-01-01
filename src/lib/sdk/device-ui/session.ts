import { page } from '$app/state';
import type { Capability } from '../types';

/**
 * Who is logged in to the device web interface (`/api/v1/auth/me`): `page.data.session`. On devices
 * without accounts everybody who logs in is the admin.
 */
export interface Session {
	user: string;
	/** The account (0 the built-in admin). */
	id: number;
	admin: boolean;
	/** What it may do besides using what is shared with it – its own and its groups' (admins: all). */
	caps: Capability[];
}

declare global {
	// eslint-disable-next-line @typescript-eslint/no-namespace -- how SvelteKit's types are extended
	namespace App {
		interface PageData {
			session?: Session;
		}
	}
}

/** The account has the capability (`account`: any account; admins have every one). */
export const allows = (session: Session, cap: Capability | 'account') =>
	cap === 'account' || session.admin || session.caps.includes(cap);

/** The logged-in account has the capability. */
export const can = (cap: Capability | 'account') =>
	!!page.data.session && allows(page.data.session, cap);
