import { api } from '#sdk/device-ui';
import { device } from '#device-ui/device.ts';
import type { LayoutLoad } from './$types';

export const load: LayoutLoad = async () => {
	const info = await api<{ name?: string }>('/api/v1/info').catch(() => undefined);
	return { device: { ...device, name: info?.name || device.name } };
};
