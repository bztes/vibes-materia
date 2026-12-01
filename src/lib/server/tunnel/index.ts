/** The app's side of device tunnels: who may connect, and keeping a device's last-seen time. */
import { eq } from 'drizzle-orm';
import { db } from '../db/index.ts';
import { device } from '../db/schema.ts';
import { deviceFromToken } from '../deploy.ts';
import { onTunnel, setTunnelAuth } from './core.ts';

export { deviceConnection, deviceFetch } from './core.ts';

/** Called once at startup (hooks `init`). */
export function initTunnels() {
	setTunnelAuth(async (deviceId, token) => {
		try {
			const req = new Request('http://tunnel', { headers: { authorization: `Bearer ${token}` } });
			await deviceFromToken(req, deviceId);
			return true;
		} catch {
			return false;
		}
	});
	onTunnel((deviceId) => {
		void db
			.update(device)
			.set({ lastSeenAt: new Date() })
			.where(eq(device.id, deviceId))
			.catch(() => {});
	});
}
