/** Admin only (`requireAdmin`): users, sign-up, server settings, email and build runners. */
import * as v from 'valibot';
import { error } from '@sveltejs/kit';
import { asc, count, eq, getTableColumns } from 'drizzle-orm';
import { command, query } from '$app/server';
import { createUser, emailFree, requireAdmin } from '#lib/server/auth.ts';
import { setUserEmail, signOutEverywhere } from '#lib/server/login-link.ts';
import { smtpTransport } from '#lib/server/mail.ts';
import { passkeyCounts, removeAllPasskeys } from '#lib/server/passkey.ts';
import { db } from '#lib/server/db/index.ts';
import { device, runner, user } from '#lib/server/db/schema.ts';
import { runningOn } from '#lib/server/builds/queue.ts';
import { dropRunnerJobs } from '#lib/server/builds/runner.ts';
import {
	forgetRunner,
	newRunnerToken,
	runnerEvents,
	runnerOnline,
	waitForRunners
} from '#lib/server/builds/runners.ts';
import { getSetting, setSetting, type SmtpSettings } from '#lib/server/settings.ts';
import { exportSetup, importSetup } from '#lib/server/setup.ts';
import { getSignUp } from './auth.remote.ts';
import { email, name, uuid } from './schemas.ts';

export const listUsers = query(async () => {
	requireAdmin();
	const users = await db
		.select({
			id: user.id,
			email: user.email,
			name: user.name,
			role: user.role,
			disabled: user.disabled,
			createdAt: user.createdAt,
			lastLoginAt: user.lastLoginAt
		})
		.from(user)
		.orderBy(asc(user.createdAt));
	const devices = await db
		.select({ ownerId: device.ownerId, n: count() })
		.from(device)
		.groupBy(device.ownerId);
	const passkeys = await passkeyCounts();
	return users.map((u) => ({
		...u,
		devices: devices.find((d) => d.ownerId === u.id)?.n ?? 0,
		passkeys: passkeys.get(u.id) ?? 0
	}));
});

async function adminsLeft(except: string) {
	const admins = await db
		.select({ id: user.id, disabled: user.disabled })
		.from(user)
		.where(eq(user.role, 'admin'));
	return admins.filter((a) => a.id !== except && !a.disabled).length;
}

export const updateUser = command(
	v.object({
		id: uuid,
		role: v.optional(v.picklist(['admin', 'user'])),
		disabled: v.optional(v.boolean())
	}),
	async ({ id, role, disabled }) => {
		const me = requireAdmin();
		if ((role === 'user' || disabled) && !(await adminsLeft(id)))
			error(409, 'At least one active admin must remain.');
		if (id === me.id && disabled) error(409, 'You can’t disable yourself.');
		await db
			.update(user)
			.set({ ...(role && { role }), ...(disabled !== undefined && { disabled }) })
			.where(eq(user.id, id));
		if (disabled) await signOutEverywhere(id);
		void listUsers().refresh();
	}
);

export const deleteUser = command(uuid, async (id) => {
	const me = requireAdmin();
	if (id === me.id) error(409, 'You can’t delete yourself.');
	if (!(await adminsLeft(id))) error(409, 'At least one active admin must remain.');
	await db.delete(user).where(eq(user.id, id));
	void listUsers().refresh();
});

/** For users who lost their devices: removes all their passkeys and signs them out. */
export const resetPasskeys = command(uuid, async (id) => {
	const me = requireAdmin();
	if (id === me.id) error(409, 'Remove your own passkeys under Settings.');
	await Promise.all([removeAllPasskeys(id), signOutEverywhere(id)]);
	void listUsers().refresh();
});

/** Where a user's sign-in links go. Signs them out everywhere and tells the old address. */
export const setEmail = command(v.object({ id: uuid, email }), async ({ id, email }) => {
	const me = requireAdmin();
	if (id === me.id) error(409, 'Change your own email under Settings.');
	const [old] = await db
		.select({ id: user.id, email: user.email, name: user.name })
		.from(user)
		.where(eq(user.id, id));
	if (!old) error(404, 'No such user.');
	if (old.email === email) return;
	if (!(await emailFree(email, id))) error(409, 'An account with this email exists.');
	await setUserEmail(old, email);
	void listUsers().refresh();
});

/** Adds an account. The user signs in with a link sent to the address, then adds a passkey. */
export const inviteUser = command(
	v.object({ name, email, role: v.picklist(['admin', 'user']) }),
	async (input) => {
		requireAdmin();
		if (!(await emailFree(input.email))) error(409, 'An account with this email exists.');
		await createUser(input);
		void listUsers().refresh();
	}
);

export const getServerSettings = query(async () => {
	requireAdmin();
	return {
		signUpEnabled: await getSetting('signUpEnabled'),
		publicUrl: await getSetting('publicUrl')
	};
});

export const saveServerSettings = command(
	v.object({
		signUpEnabled: v.optional(v.boolean()),
		publicUrl: v.optional(
			v.union([
				v.literal(''),
				v.pipe(v.string(), v.trim(), v.url('An http(s):// URL, e.g. http://192.168.1.10:3000'))
			])
		)
	}),
	async (input) => {
		requireAdmin();
		if (input.signUpEnabled !== undefined) await setSetting('signUpEnabled', input.signUpEnabled);
		if (input.publicUrl !== undefined)
			await setSetting('publicUrl', input.publicUrl.replace(/\/$/, ''));
		void getServerSettings().refresh();
		void getSignUp().refresh();
	}
);

export const listRunners = query(async () => {
	requireAdmin();
	const columns = getTableColumns(runner);
	const { id, name, idfVersion, concurrency, enabled, lastSeen, createdAt } = columns;
	return db
		.select({ id, name, idfVersion, concurrency, enabled, lastSeen, createdAt })
		.from(runner)
		.orderBy(asc(runner.createdAt));
});

const runnerId = v.pipe(v.string(), v.uuid());

/** Adds a runner; answers its token, which is shown once. */
export const addRunner = command(
	v.object({ name: v.pipe(v.string(), v.trim(), v.minLength(1), v.maxLength(80)) }),
	async ({ name }) => {
		requireAdmin();
		const { token, tokenHash } = newRunnerToken();
		await db.insert(runner).values({ name, tokenHash });
		runnerEvents.emit('change');
		void listRunners().refresh();
		return { token };
	}
);

export const setRunnerEnabled = command(
	v.object({ id: runnerId, enabled: v.boolean() }),
	async ({ id, enabled }) => {
		requireAdmin();
		await db.update(runner).set({ enabled }).where(eq(runner.id, id));
		runnerEvents.emit('change');
		runnerEvents.emit('ready');
		void listRunners().refresh();
	}
);

/** Deletes a runner; its token stops working at once. */
export const deleteRunner = command(runnerId, async (id) => {
	requireAdmin();
	await db.delete(runner).where(eq(runner.id, id));
	dropRunnerJobs(id);
	forgetRunner(id);
	void listRunners().refresh();
});

export type RunnerStatus = 'disabled' | 'offline' | 'idle' | 'building';

async function runnerStatuses() {
	const rows = await db.select().from(runner);
	return Object.fromEntries(
		rows.map((r) => {
			const busy = runningOn(r.id);
			const status: RunnerStatus = !r.enabled
				? 'disabled'
				: !runnerOnline(r.id)
					? 'offline'
					: busy
						? 'building'
						: 'idle';
			return [r.id, { status, busy }];
		})
	);
}

/** What every runner is doing right now, by id. */
export const runnerStatus = query.live(async function* () {
	requireAdmin();
	while (true) {
		yield await runnerStatuses();
		await waitForRunners();
	}
});

/** A user's locations, firmwares and devices, as a file to import elsewhere. */
export const exportUserSetup = command(uuid, async (id) => {
	requireAdmin();
	return exportSetup(id);
});

/** Adds an exported setup to a user's account. */
export const importUserSetup = command(
	v.object({ id: uuid, setup: v.unknown() }),
	async ({ id, setup }) => {
		requireAdmin();
		const [u] = await db.select({ id: user.id }).from(user).where(eq(user.id, id));
		if (!u) error(404, 'No such user.');
		const counts = await importSetup(id, setup);
		void listUsers().refresh();
		return counts;
	}
);

const MASK = '••••••••';

/** Mail server for sign-in links and confirmation codes. The password never leaves the server. */
export const getSmtp = query(async () => {
	requireAdmin();
	const smtp = await getSetting('smtp');
	return smtp && { ...smtp, password: smtp.password ? MASK : '' };
});

const smtpSchema = v.object({
	host: v.pipe(v.string(), v.trim(), v.nonEmpty('Enter the SMTP host.')),
	port: v.pipe(v.number(), v.integer(), v.minValue(1), v.maxValue(65535)),
	secure: v.boolean(),
	username: v.optional(v.pipe(v.string(), v.trim())),
	password: v.optional(v.string()),
	from: v.pipe(v.string(), v.trim(), v.nonEmpty('Enter the sender address.'))
});

/** Keeps the stored password when the masked placeholder is sent back. */
async function withPassword(next: SmtpSettings): Promise<SmtpSettings> {
	if (next.password !== MASK) return next;
	return { ...next, password: (await getSetting('smtp'))?.password };
}

/** `null` removes the mail server: links and codes go to the log again. */
export const saveSmtp = command(v.nullable(smtpSchema), async (input) => {
	requireAdmin();
	await setSetting('smtp', input && (await withPassword(input)));
	void getSmtp().refresh();
});

/** Connects and logs in, without sending anything. */
export const verifySmtp = command(smtpSchema, async (input) => {
	requireAdmin();
	try {
		await smtpTransport(await withPassword(input)).verify();
	} catch (e) {
		error(400, smtpError(e));
	}
});

/** A readable message; connection errors to several addresses come as an AggregateError without one. */
function smtpError(e: unknown): string {
	if (e instanceof AggregateError && !e.message && e.errors.length) return smtpError(e.errors[0]);
	return e instanceof Error ? e.message || e.name : String(e);
}
