import { sql } from 'drizzle-orm';
import {
	index,
	integer,
	sqliteTable,
	text,
	uniqueIndex,
	type AnySQLiteColumn
} from 'drizzle-orm/sqlite-core';
import type { FirmwareConfig } from '#lib/core/model.ts';
import type { BuildStatus, DeployMethod, DeployState, SlotArtifacts } from '#lib/types.ts';

export type * from '#lib/types.ts';

const now = sql`(cast(unixepoch('subsecond') * 1000 as integer))`;
const createdAt = integer('created_at', { mode: 'timestamp_ms' }).notNull().default(now);
const updatedAt = () =>
	integer('updated_at', { mode: 'timestamp_ms' })
		.notNull()
		.default(now)
		.$onUpdate(() => new Date());
const id = () =>
	text('id')
		.primaryKey()
		.$defaultFn(() => crypto.randomUUID());

export type Role = 'admin' | 'user';

export const user = sqliteTable('user', {
	id: id(),
	/** You sign in with it; sign-in links and confirmation codes go here. */
	email: text('email').notNull().unique(),
	name: text('name').notNull(),
	role: text('role').$type<Role>().notNull().default('user'),
	disabled: integer('disabled', { mode: 'boolean' }).notNull().default(false),
	lastLoginAt: integer('last_login_at', { mode: 'timestamp_ms' }),
	createdAt
});

/** Login sessions; the id is the SHA-256 of the cookie value. */
export const session = sqliteTable(
	'session',
	{
		id: text('id').primaryKey(),
		userId: text('user_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		expiresAt: integer('expires_at', { mode: 'timestamp_ms' }).notNull(),
		/** Last sign-in or "confirm it's you" (null for sessions from older versions). */
		verifiedAt: integer('verified_at', { mode: 'timestamp_ms' }),
		createdAt
	},
	(t) => [index('session_user_idx').on(t.userId)]
);

/** A sign-in link that was sent out; the id is the SHA-256 of its token. Works once. */
export const loginToken = sqliteTable(
	'login_token',
	{
		id: text('id').primaryKey(),
		userId: text('user_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		/** Where to go after signing in. */
		next: text('next').notNull().default('/'),
		expiresAt: integer('expires_at', { mode: 'timestamp_ms' }).notNull()
	},
	(t) => [index('login_token_user_idx').on(t.userId)]
);

/** A WebAuthn credential (its id is the row's `key`); the public key is base64url. */
export type PasskeyData = {
	publicKey: string;
	/** Signature counter, 0 for most synced passkeys. */
	counter: number;
	transports?: string[];
	/** Synced to other devices (password manager, iCloud Keychain, …). */
	backedUp: boolean;
	name: string;
};

/** Login credentials (passkeys). */
export const credential = sqliteTable(
	'credential',
	{
		id: id(),
		userId: text('user_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		type: text('type', { enum: ['passkey'] }).notNull(),
		/** What a sign-in looks the credential up by, unique per type (passkey: the WebAuthn credential id). */
		key: text('key').notNull(),
		data: text('data', { mode: 'json' }).$type<PasskeyData>().notNull(),
		createdAt,
		lastUsedAt: integer('last_used_at', { mode: 'timestamp_ms' })
	},
	(t) => [
		index('credential_user_type_idx').on(t.userId, t.type),
		uniqueIndex('credential_type_key_unique').on(t.type, t.key)
	]
);

/** Server-wide settings, one row per key (`server/settings.ts`). */
export const setting = sqliteTable('setting', {
	key: text('key').primaryKey(),
	value: text('value', { mode: 'json' }).notNull()
});

export type DeviceKind = 'hub' | 'device';

/** What a board last told the app (update reports), per slot. */
export interface SlotReport {
	running?: number;
	state?: string;
	message?: string;
	at?: number;
}

/** A location with its own devices, e.g. "Home" or "Parents". */
export const location = sqliteTable(
	'location',
	{
		id: id(),
		ownerId: text('owner_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		name: text('name').notNull(),
		createdAt
	},
	(t) => [index('location_owner_idx').on(t.ownerId)]
);

/** A firmware: boards, features and peripherals – built once, installed on any number of devices. */
export const firmware = sqliteTable(
	'firmware',
	{
		id: id(),
		ownerId: text('owner_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		name: text('name').notNull(),
		kind: text('kind').$type<DeviceKind>().notNull(),
		config: text('config', { mode: 'json' }).$type<FirmwareConfig>().notNull(),
		/** Next build number (builds count up). */
		nextVersion: integer('next_version').notNull().default(1),
		createdAt,
		updatedAt: updatedAt()
	},
	(t) => [index('firmware_owner_idx').on(t.ownerId)]
);

/** A board running a firmware. Its settings are on the board only (`/api/v1/config`). */
export const device = sqliteTable(
	'device',
	{
		id: id(),
		ownerId: text('owner_id')
			.notNull()
			.references(() => user.id, { onDelete: 'cascade' }),
		/** The app refuses to delete a firmware with devices (cascade: deleting its owner works). */
		firmwareId: text('firmware_id')
			.notNull()
			.references(() => firmware.id, { onDelete: 'cascade' }),
		name: text('name').notNull(),
		/** The firmware's kind, kept here for queries (hubs of a location). */
		kind: text('kind').$type<DeviceKind>().notNull(),
		/** Where it lives; null: no location. */
		locationId: text('location_id').references(() => location.id, { onDelete: 'set null' }),
		/** Bearer token of the device: its REST API, update pulls and reports. */
		apiToken: text('api_token').notNull(),
		/** After rotating: the token the board still has, until it gets its new settings. */
		previousToken: text('previous_token'),
		/** Hub the device reaches the app through (updates, access). */
		hubId: text('hub_id').references((): AnySQLiteColumn => device.id, { onDelete: 'set null' }),
		lastSeenAt: integer('last_seen_at', { mode: 'timestamp_ms' }),
		reported: text('reported', { mode: 'json' })
			.$type<Record<string, SlotReport>>()
			.notNull()
			.default({}),
		createdAt,
		updatedAt: updatedAt()
	},
	(t) => [index('device_owner_idx').on(t.ownerId), index('device_firmware_idx').on(t.firmwareId)]
);

export const build = sqliteTable(
	'build',
	{
		id: id(),
		firmwareId: text('firmware_id')
			.notNull()
			.references(() => firmware.id, { onDelete: 'cascade' }),
		userId: text('user_id').references(() => user.id, { onDelete: 'set null' }),
		version: integer('version').notNull(),
		status: text('status').$type<BuildStatus>().notNull().default('queued'),
		config: text('config', { mode: 'json' }).$type<FirmwareConfig>().notNull(),
		slots: text('slots', { mode: 'json' })
			.$type<Record<string, SlotArtifacts>>()
			.notNull()
			.default({}),
		/** Slot currently compiling. */
		step: text('step'),
		error: text('error'),
		runnerId: text('runner_id'),
		createdAt,
		startedAt: integer('started_at', { mode: 'timestamp_ms' }),
		finishedAt: integer('finished_at', { mode: 'timestamp_ms' })
	},
	(t) => [index('build_firmware_idx').on(t.firmwareId)]
);

/** Getting a build onto a slot of a device. */
export const deployment = sqliteTable(
	'deployment',
	{
		id: id(),
		deviceId: text('device_id')
			.notNull()
			.references(() => device.id, { onDelete: 'cascade' }),
		buildId: text('build_id')
			.notNull()
			.references(() => build.id, { onDelete: 'cascade' }),
		slot: text('slot').notNull(),
		version: integer('version').notNull(),
		method: text('method').$type<DeployMethod>().notNull(),
		state: text('state').$type<DeployState>().notNull().default('pending'),
		message: text('message'),
		createdAt,
		updatedAt: updatedAt()
	},
	(t) => [index('deployment_device_idx').on(t.deviceId, t.slot)]
);

/** Where firmware is compiled: a runner (runner/runner.py), added by an admin. */
export const runner = sqliteTable('runner', {
	id: id(),
	name: text('name').notNull(),
	/** SHA-256 of the runner's token, which is shown once. */
	tokenHash: text('token_hash').notNull().unique(),
	/** Reported by the runner; null until it first polls. */
	idfVersion: text('idf_version'),
	/** Parallel builds. */
	concurrency: integer('concurrency').notNull().default(1),
	enabled: integer('enabled', { mode: 'boolean' }).notNull().default(true),
	lastSeen: integer('last_seen', { mode: 'timestamp_ms' }),
	createdAt
});
