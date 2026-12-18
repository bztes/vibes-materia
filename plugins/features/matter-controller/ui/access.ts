/**
 * Who may do what with a device, scene or automation (the hub's access lists, espm_users.cpp).
 * Each has an owner and is shared with accounts (`u<id>`), groups (`g<id>`) or everyone (`*`) at a
 * level; the owner, admins and accounts with the capability of its kind have full access.
 */
import { api } from '#sdk/device-ui';
import type { Capability, CapabilityDef } from '#sdk/types.ts';
import { AUTOMATIONS, DEVICES, SCENES } from '../capabilities';

/**
 * What one may do, as Unix permission bits: `r` (4) see it, `w` (2) change it, `x` (1) run it;
 * `OWN` (8) on top: owners, admins and capabilities, who also share, give away and delete.
 */
export const R = 4;
export const W = 2;
export const X = 1;
const OWN = 8;
/** A number 0–15 of these bits. */
export type Level = number;

/** What is shared: `r--`, `r-x` or `rwx`. `NONE` takes away a device's share on one of its endpoints. */
export const NONE = 0;
export const VIEW = R;
export const RUN = R | X;
export const EDIT = R | W | X;
export const FULL = EDIT | OWN;
export const SHARE_LEVELS = [VIEW, RUN, EDIT] as const;

/** `{"u3": 5, "g1": 4, "*": 4}`. */
export type Share = Record<string, Level>;

/**
 * Has every bit of `need`. Only for showing controls: the hub checks every request itself. The hub
 * sends `access` with everything (this UI is built into its firmware); missing, as in stories: full.
 */
export const allowed = (have: Level | undefined, need: Level) => ((have ?? FULL) & need) === need;

/** `rwx`-style, e.g. `r-x`. */
const bitsText = (level: Level) =>
	(level & R ? 'r' : '-') + (level & W ? 'w' : '-') + (level & X ? 'x' : '-');

/** What the hub tells about the owner and the caller's access of each device, scene and automation. */
export interface Owned {
	owner?: string;
	/** The owner's account id, 0: the built-in admin. */
	ownerId?: number;
	mine?: boolean;
	access?: Level;
	/** With full access only. */
	share?: Share;
}

/** A device, scene or automation as the account pages list them. */
export type Item = Owned & { id: number; name: string };

/** Shared with anyone. */
export const isShared = (share: Share | undefined) =>
	Object.values(share ?? {}).some((level) => level !== NONE);

/** Whose it is or whether it is shared, in short (a dialog's Sharing line). */
export const shareLine = (item: Owned) =>
	!item.mine ? `From ${item.owner}` : isShared(item.share) ? 'Shared with others' : 'Only you';

export type ResourceKind = 'device' | 'scene' | 'automation';

/** What each level means for each kind of thing. */
export const LEVEL_INFO: Record<
	ResourceKind,
	Record<(typeof SHARE_LEVELS)[number], { label: string; description: string }>
> = {
	device: {
		[VIEW]: { label: 'Can view', description: 'See its state and history' },
		[RUN]: { label: 'Can run', description: 'Also switch and set it' },
		[EDIT]: { label: 'Can edit', description: 'Also rename and tag it' }
	},
	scene: {
		[VIEW]: { label: 'Can view', description: 'See it' },
		[RUN]: { label: 'Can run', description: 'Also run it' },
		[EDIT]: { label: 'Can edit', description: 'Also change its devices and name' }
	},
	automation: {
		[VIEW]: { label: 'Can view', description: 'See it' },
		[RUN]: {
			label: 'Can run',
			description: 'Also run its actions by hand, without trigger or conditions'
		},
		[EDIT]: { label: 'Can edit', description: 'Also switch it on and off and change what it does' }
	}
};

/** The label of a level: a preset's, else its bits. */
export const levelLabel = (kind: ResourceKind, level: Level) =>
	level === NONE
		? 'No access'
		: allowed(level, OWN)
			? 'Full access'
			: (LEVEL_INFO[kind][level]?.label ?? bitsText(level));

/** The capability that gives full access to every thing of a kind. */
export const KIND_CAP: Record<ResourceKind, CapabilityDef> = {
	device: DEVICES,
	scene: SCENES,
	automation: AUTOMATIONS
};

/** An account of the hub (`/api/v1/auth/accounts`); for non-admins only `id` and `name`. */
export interface Account {
	id: number;
	name: string;
	/** Has every capability. */
	admin?: boolean;
	/** Its own capabilities. */
	caps?: Capability[];
	/** With its groups'. */
	allCaps?: Capability[];
	/** Group ids. */
	groups?: number[];
	/** The admin whose password is set in the app. */
	builtin?: boolean;
	/** Still has a generated password. */
	mustChange?: boolean;
	/** Only in the answer to creating it or resetting its password. */
	password?: string;
}

/** A group of accounts; for non-admins only `id` and `name`. */
export interface Group {
	id: number;
	name: string;
	caps?: Capability[];
	/** Account ids. */
	members?: number[];
}

export interface Directory {
	accounts: Account[];
	groups?: Group[];
}

/** Who a share key is: an account, a group or everyone. */
export type Principal =
	| { kind: 'account'; key: string; name: string; account: Account }
	| { kind: 'group'; key: string; name: string; group: Group }
	| { kind: 'everyone'; key: '*'; name: string };

const EVERYONE: Principal = { kind: 'everyone', key: '*', name: 'Everyone' };

/** Everyone to share with: groups, then accounts (not the built-in admin, who has everything). */
export function principals(dir: Directory | undefined): Principal[] {
	if (!dir) return [];
	return [
		...(dir.groups ?? []).map((group): Principal => ({
			kind: 'group',
			key: `g${group.id}`,
			name: group.name,
			group
		})),
		...dir.accounts
			.filter((a) => !a.builtin)
			.map((account): Principal => ({
				kind: 'account',
				key: `u${account.id}`,
				name: account.name,
				account
			}))
	];
}

/** The principal of a share key, also for accounts or groups that are gone. */
export function principalOf(key: string, dir: Directory | undefined): Principal {
	if (key === '*') return EVERYONE;
	return (
		principals(dir).find((p) => p.key === key) ??
		(key.startsWith('g')
			? { kind: 'group', key, name: 'Deleted group', group: { id: Number(key.slice(1)), name: '' } }
			: {
					kind: 'account',
					key,
					name: 'Deleted account',
					account: { id: Number(key.slice(1)), name: '' }
				})
	);
}

/** The names of an account's groups. */
export const groupNames = (account: Account, dir: Directory | undefined) =>
	(account.groups ?? [])
		.map((id) => dir?.groups?.find((g) => g.id === id)?.name)
		.filter((n): n is string => !!n);

export const membersText = (n: number) => (n === 1 ? '1 member' : `${n} members`);

/** "Only you", "Everyone", "anna, Kids +2" – for a line under a thing's name. */
export function shareSummary(share: Share | undefined, dir: Directory | undefined): string {
	const keys = Object.entries(share ?? {})
		.filter(([, level]) => level !== NONE)
		.map(([key]) => key);
	if (!keys.length) return 'Not shared';
	if (keys.includes('*')) return 'Everyone';
	const names = keys.map((k) => principalOf(k, dir).name);
	return names.length > 2
		? `${names.slice(0, 2).join(', ')} +${names.length - 2}`
		: names.join(', ');
}

/** The accounts and groups to share with (any account may list their names). */
export const loadDirectory = () => api<Directory>('/api/v1/auth/accounts');
