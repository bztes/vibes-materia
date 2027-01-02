/**
 * Firmware builds. Queued in the database, run on enabled, online runners (one build per
 * concurrency slot), each board slot of a firmware in turn (radios first). A build has nothing of a
 * device: devices get their settings in their own configuration partition. The log goes to
 * `DATA_DIR/builds/<id>/build.log`; while the build runs, its tail is kept in memory (`logTail`).
 *
 * Runners keep a workspace per firmware, slot and chip, so rebuilds are incremental. (ESP-IDF can't
 * switch the chip of a build directory.)
 */
import { createHash } from 'node:crypto';
import { createWriteStream, readFileSync } from 'node:fs';
import fs from 'node:fs/promises';
import path from 'node:path';
import { and, asc, eq, inArray, notInArray } from 'drizzle-orm';
import { DATA_DIR } from '$app/env/private';
import { chipIds } from '#sdk';
import { assemble, type SourceRef } from '#lib/core/assemble.ts';
import { normalize } from '#lib/core/engine.ts';
import { generate } from '#lib/core/generate.ts';
import { hasErrors, validate } from '#lib/core/validate.ts';
import { db } from '#lib/server/db/index.ts';
import { build, firmware, runner, type SlotArtifacts } from '#lib/server/db/schema.ts';
import { OPEN_BUILD_STATES } from '#lib/types.ts';
import { buildDeviceUi, uiSpec } from './device-ui.ts';
import { dropWorkspace, runJob, type Runner } from './runner.ts';
import { runnerEvents, runnerOnline } from './runners.ts';

const LOG_TAIL = 400;

/** A firmware source of a plugin (or the platform). */
export const readSource = ({ dir, file }: SourceRef) =>
	readFileSync(path.resolve(dir, 'firmware', file), 'utf8');

interface Running {
	runnerId: string;
	/** The log's tail. */
	lines: string[];
	abort: AbortController;
}

interface State {
	started: boolean;
	running: Map<string, Running>;
	pumping: boolean;
}

// Survives Vite HMR in development.
const g = globalThis as unknown as { __espmBuilder?: State };
const state: State = (g.__espmBuilder ??= { started: false, running: new Map(), pumping: false });

export const buildsDir = () => path.resolve(DATA_DIR, 'builds');
export const artifactDir = (id: string) => path.join(buildsDir(), path.basename(id));

export class BuildError extends Error {}

export async function startBuilder() {
	if (state.started) return;
	state.started = true;
	// Builds that were running when the server stopped won't finish.
	await db
		.update(build)
		.set({ status: 'failed', error: 'Interrupted: the server restarted.', finishedAt: new Date() })
		.where(eq(build.status, 'running'));
	// A runner that came online may take queued builds.
	runnerEvents.on('ready', () => void pump());
}

/** Builds running on a runner right now. */
export function runningOn(runnerId: string): number {
	return [...state.running.values()].filter((x) => x.runnerId === runnerId).length;
}

export async function enabledRunners() {
	return db.select().from(runner).where(eq(runner.enabled, true));
}

/** Queue a build of a firmware's saved configuration. */
export async function enqueueBuild(firmwareId: string, userId: string) {
	const [row] = await db.select().from(firmware).where(eq(firmware.id, firmwareId));
	if (!row) throw new BuildError('Firmware not found');
	const config = normalize(row.config);
	const issues = validate(config);
	if (hasErrors(issues))
		throw new BuildError(
			`Fix the configuration first: ${issues.find((i) => i.severity === 'error')!.message}`
		);
	if (!(await enabledRunners()).length)
		throw new BuildError(
			'No build runner is set up – an admin can add one under Admin → Build runners.'
		);
	const version = row.nextVersion;
	await db
		.update(firmware)
		.set({ nextVersion: version + 1, updatedAt: row.updatedAt })
		.where(eq(firmware.id, firmwareId));
	const [created] = await db
		.insert(build)
		.values({ firmwareId, userId, version, config })
		.returning({ id: build.id });
	void pump();
	return created.id;
}

export async function cancelBuild(id: string) {
	const running = state.running.get(id);
	if (running) {
		running.abort.abort();
		return;
	}
	await db
		.update(build)
		.set({ status: 'cancelled', finishedAt: new Date() })
		.where(and(eq(build.id, id), eq(build.status, 'queued')));
}

export async function logTail(id: string): Promise<string[]> {
	const running = state.running.get(id);
	if (running) return running.lines.slice(-LOG_TAIL);
	const text = await fs.readFile(path.join(artifactDir(id), 'build.log'), 'utf8').catch(() => '');
	return text.split('\n').filter(Boolean).slice(-LOG_TAIL);
}

export async function queuePosition(id: string): Promise<number | undefined> {
	const queued = await db
		.select({ id: build.id })
		.from(build)
		.where(eq(build.status, 'queued'))
		.orderBy(asc(build.createdAt));
	const i = queued.findIndex((b) => b.id === id);
	return i < 0 ? undefined : i + 1;
}

/** Start queued builds on free runners. */
async function pump() {
	if (state.pumping) return;
	state.pumping = true;
	try {
		for (;;) {
			const runners = await enabledRunners();
			const free = runners.find((r) => runnerOnline(r.id) && runningOn(r.id) < r.concurrency);
			if (!free) return;
			const [next] = await db
				.select()
				.from(build)
				.where(eq(build.status, 'queued'))
				.orderBy(asc(build.createdAt))
				.limit(1);
			if (!next) return;
			await start(next, free);
		}
	} finally {
		state.pumping = false;
	}
}

async function start(row: typeof build.$inferSelect, r: Runner) {
	const dir = artifactDir(row.id);
	await fs.mkdir(dir, { recursive: true });
	const lines: string[] = [];
	const abort = new AbortController();
	state.running.set(row.id, { runnerId: r.id, lines, abort });
	await db
		.update(build)
		.set({ status: 'running', startedAt: new Date(), runnerId: r.id })
		.where(eq(build.id, row.id));

	const file = createWriteStream(path.join(dir, 'build.log'));
	const log = (line: string) => {
		lines.push(line);
		if (lines.length > LOG_TAIL * 2) lines.splice(0, LOG_TAIL);
		file.write(line + '\n');
	};
	const finish = async () => {
		let result: Partial<typeof build.$inferInsert>;
		try {
			result = { status: 'success', slots: await run(row, r, log, abort.signal) };
			log('✔ Build finished.');
		} catch (err) {
			const cancelled = abort.signal.aborted;
			const error = cancelled ? 'Cancelled.' : err instanceof Error ? err.message : String(err);
			result = { status: cancelled ? 'cancelled' : 'failed', error };
			log(`✘ ${error}`);
		}
		// The log is complete before the build is: nobody asks for it again after that.
		await new Promise((done) => file.end(done));
		await db
			.update(build)
			.set({ ...result, step: null, finishedAt: new Date() })
			.where(eq(build.id, row.id));
	};
	void finish().finally(() => {
		state.running.delete(row.id);
		void pump();
	});
}

interface FlasherArgs {
	flash_settings: { flash_mode: string; flash_size: string; flash_freq: string };
	flash_files: Record<string, string>;
	app: { offset: string; file: string };
	extra_esptool_args: { chip: string };
}

async function run(
	row: typeof build.$inferSelect,
	r: Runner,
	log: (line: string) => void,
	signal: AbortSignal
): Promise<Record<string, SlotArtifacts>> {
	const [fw] = await db.select().from(firmware).where(eq(firmware.id, row.firmwareId));
	if (!fw) throw new Error('The firmware was deleted.');
	const a = assemble(normalize(row.config), { version: row.version, buildId: row.id });
	// Slots another one embeds are built before it; then those flashed first.
	const generated = generate(a, readSource, row.version);
	const embedded = new Set(generated.flatMap((p) => p.embeds.map((e) => e.slot)));
	const projects = generated.sort(
		(x, y) =>
			Number(embedded.has(y.slot)) - Number(embedded.has(x.slot)) ||
			Number(y.flashFirst) - Number(x.flashFirst)
	);
	log(
		`Building "${fw.name}" version ${row.version} on runner "${r.name}" (${projects.length} board${projects.length > 1 ? 's' : ''})`
	);

	const out: Record<string, SlotArtifacts> = {};
	for (const project of projects) {
		if (signal.aborted) throw new Error('Cancelled.');
		await db.update(build).set({ step: project.slot }).where(eq(build.id, row.id));
		log(`── ${project.name}: ${project.board} (${project.target}) ──`);
		const files: Record<string, string | Buffer> = { ...project.files };
		// The main board carries the apps of the boards it flashes over a wire.
		for (const e of project.embeds)
			files[`main/${e.file}`] = await fs.readFile(
				path.join(artifactDir(row.id), e.slot, 'app.bin')
			);
		if (project.needsUi) {
			const ui = await buildDeviceUi(uiSpec(a), log);
			for (const [name, content] of Object.entries(ui)) files[`main/${name}`] = content;
		}
		dropWorkspace(r, sharedWorkspaceName(fw.id, project.slot));
		// The runner uploads its build directory's images here.
		const upload = path.join(artifactDir(row.id), `.runner-${project.slot}`);
		await fs.rm(upload, { recursive: true, force: true });
		try {
			const exit = await runJob(
				r,
				{
					id: `${row.id}-${project.slot}`,
					workspace: workspaceName(fw.id, project.slot, project.target),
					files,
					dir: upload
				},
				log,
				signal
			);
			if (signal.aborted) throw new Error('Cancelled.');
			if (exit !== 0) throw new Error(`${project.name}: idf.py build failed (exit code ${exit}).`);
			out[project.slot] = await collect(
				(f) => fs.readFile(path.join(upload, ...f.split('/'))),
				artifactDir(row.id),
				project,
				log
			);
		} finally {
			await fs.rm(upload, { recursive: true, force: true });
		}
	}
	return out;
}

/** A Matter device's app with the Matter OTA header, next to its app.bin. */
const MATTER_OTA_FILE = 'matter.ota';

const workspaceName = (firmwareId: string, slot: string, target: string) =>
	`${firmwareId}-${slot}-${target}`;
/** The workspace of a slot from when all chips shared one. */
const sharedWorkspaceName = (firmwareId: string, slot: string) => `${firmwareId}-${slot}`;

/** Copies a slot's images from the runner's artifacts (`read`: a file of its build directory). */
async function collect(
	read: (file: string) => Promise<Buffer>,
	dest: string,
	project: {
		slot: string;
		name: string;
		board: string;
		target: string;
		flashFirst: boolean;
		configPartition?: { offset: number; size: number };
		wired: boolean;
	},
	log: (l: string) => void
): Promise<SlotArtifacts> {
	const args = JSON.parse((await read('flasher_args.json')).toString('utf8')) as FlasherArgs;
	const { chip } = args.extra_esptool_args;
	if (chip !== project.target)
		throw new Error(`${project.name}: the runner built for ${chip} instead of ${project.target}.`);
	const slotDir = path.join(dest, project.slot);
	await fs.mkdir(slotDir, { recursive: true });
	const parts = [];
	let end = 0;
	const chunks: { offset: number; data: Buffer }[] = [];
	for (const [offsetHex, file] of Object.entries(args.flash_files)) {
		const data = await read(file);
		const name = path.basename(file);
		const offset = parseInt(offsetHex, 16);
		await fs.writeFile(path.join(slotDir, name), data);
		parts.push({ file: name, offset, size: data.length });
		chunks.push({ offset, data });
		end = Math.max(end, offset + data.length);
	}
	// One image for "flash at 0x0" tools.
	const merged = Buffer.alloc(end, 0xff);
	for (const c of chunks) c.data.copy(merged, c.offset);
	await fs.writeFile(path.join(slotDir, 'merged.bin'), merged);
	const appFile = path.basename(args.app.file);
	const app = await read(args.app.file);
	await fs.writeFile(path.join(slotDir, 'app.bin'), app);
	log(`${project.name}: app ${(app.length / 1024).toFixed(0)} KB (${appFile})`);
	// Matter devices: the same app with the Matter OTA header (what their hub sends them).
	const matterImage = await read(appFile.replace(/\.bin$/, '-ota.bin')).catch(() => undefined);
	if (matterImage) await fs.writeFile(path.join(slotDir, MATTER_OTA_FILE), matterImage);
	return {
		name: project.name,
		board: project.board,
		chip,
		flashFirst: project.flashFirst,
		viaMain: project.wired,
		flashMode: args.flash_settings.flash_mode,
		flashFreq: args.flash_settings.flash_freq,
		flashSize: args.flash_settings.flash_size,
		parts,
		app: 'app.bin',
		appSize: app.length,
		merged: 'merged.bin',
		...(matterImage ? { matterOta: MATTER_OTA_FILE, matterOtaSize: matterImage.length } : {}),
		sha256: createHash('sha256').update(app).digest('hex'),
		config: project.configPartition
	};
}

export async function getBuild(id: string) {
	const [row] = await db.select().from(build).where(eq(build.id, id));
	return row;
}

/** Delete a finished build with its artifacts. */
export async function deleteBuild(id: string) {
	const [row] = await db
		.delete(build)
		.where(and(eq(build.id, id), notInArray(build.status, OPEN_BUILD_STATES)))
		.returning({ id: build.id });
	if (!row) throw new BuildError('Cancel the build first');
	await fs.rm(artifactDir(id), { recursive: true, force: true });
}

/** Artifacts and (on the online runners) workspaces of firmwares about to be deleted. */
export async function deleteBuildsOf(firmwareIds: string[]) {
	const rows = await db
		.select({ id: build.id })
		.from(build)
		.where(inArray(build.firmwareId, firmwareIds));
	for (const r of rows) await fs.rm(artifactDir(r.id), { recursive: true, force: true });
	const online = (await enabledRunners()).filter((r) => runnerOnline(r.id));
	for (const id of firmwareIds)
		for (const slot of ['main', 'radio'])
			for (const name of [
				sharedWorkspaceName(id, slot),
				...chipIds.map((target) => workspaceName(id, slot, target))
			])
				for (const r of online) dropWorkspace(r, name);
}
