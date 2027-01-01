import * as v from 'valibot';
import { error } from '@sveltejs/kit';
import { and, eq } from 'drizzle-orm';
import { command, query } from '$app/server';
import { db } from '#lib/server/db/index.ts';
import { deployment } from '#lib/server/db/schema.ts';
import {
	blockedOta,
	createDeployment,
	deploymentsOf,
	otaMethod,
	release,
	setDeploymentState
} from '#lib/server/deploy.ts';
import { getBuild } from '#lib/server/builds/queue.ts';
import { ownedDevice } from '#lib/server/devices.ts';
import { normalize } from '#lib/core/engine.ts';
import { OPEN_DEPLOY_STATES } from '#lib/types.ts';
import { getDevice } from './devices.remote.ts';
import { uuid } from './schemas.ts';

/**
 * Install a build of the device's firmware on one device: `usb` records a flash the browser does,
 * `ota` releases it for the device to pull (directly or through its hub).
 */
export const deploy = command(
	v.object({
		buildId: uuid,
		deviceId: uuid,
		slot: v.pipe(v.string(), v.regex(/^[a-z0-9-]{1,24}$/)),
		method: v.picklist(['usb', 'ota'])
	}),
	async ({ buildId, deviceId, slot, method }) => {
		const b = await getBuild(buildId);
		if (!b) error(404, 'Build not found');
		const dev = await ownedDevice(deviceId);
		if (dev.firmwareId !== b.firmwareId) error(400, 'That build is of another firmware.');
		let row;
		if (method === 'usb') row = await createDeployment(buildId, deviceId, slot, 'usb');
		else {
			const ota = otaMethod(normalize(b.config), slot);
			if (!ota) error(400, 'This build can only be installed over USB.');
			const blocked = blockedOta(dev, ota);
			if (blocked) error(400, blocked);
			row = await release(buildId, dev, slot, ota);
		}
		void deployments(deviceId).refresh();
		return { id: row.id };
	}
);

/** The browser reports how USB flashing went (firmware and configuration). */
export const reportUsb = command(
	v.object({
		id: uuid,
		ok: v.boolean(),
		message: v.optional(v.pipe(v.string(), v.maxLength(300)))
	}),
	async ({ id, ok, message }) => {
		const [d] = await db
			.select()
			.from(deployment)
			.where(and(eq(deployment.id, id), eq(deployment.method, 'usb')));
		if (!d) error(404, 'Deployment not found');
		await ownedDevice(d.deviceId);
		await setDeploymentState(id, ok ? 'done' : 'failed', message);
		void deployments(d.deviceId).refresh();
		void getDevice(d.deviceId).refresh();
	}
);

export const cancelDeployment = command(uuid, async (id) => {
	const [d] = await db.select().from(deployment).where(eq(deployment.id, id));
	if (!d) error(404, 'Deployment not found');
	await ownedDevice(d.deviceId);
	if (OPEN_DEPLOY_STATES.includes(d.state))
		await setDeploymentState(id, 'superseded', 'Cancelled.');
	void deployments(d.deviceId).refresh();
});

/** Deployments of a device, newest first. */
export const deployments = query(uuid, async (deviceId) => {
	await ownedDevice(deviceId);
	return deploymentsOf(deviceId);
});
