import type { Capability } from '../types';

/**
 * Who is logged in to the device web interface (set by the shell). On devices without accounts
 * everybody who logs in is the admin. `id`: the account (0 the built-in admin). `caps`: what the
 * account may do besides using what is shared with it – its own and its groups' (admins: all).
 */
export const session = $state<{ user: string; id: number; admin: boolean; caps: Capability[] }>({
	user: 'admin',
	id: 0,
	admin: true,
	caps: ['admin']
});

/** The logged-in account has the capability (`account`: any account; admins have every one). */
export const can = (cap: Capability | 'account') =>
	cap === 'account' || session.admin || session.caps.includes(cap);
