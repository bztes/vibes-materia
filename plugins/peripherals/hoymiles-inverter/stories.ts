import type { Story } from '#sdk/device-ui';
import InverterWidget from './ui/InverterWidget.svelte';

const story = (name: string, state: Record<string, unknown>): Story => ({
	name,
	page: 'settings',
	tab: 'Inverter',
	component: InverterWidget,
	props: { uid: 'solar1' },
	api: {
		'GET /api/v1/peripherals/solar1': state,
		'POST /api/v1/peripherals/solar1': { ok: true }
	}
});

export default [
	story('Producing', {
		online: true,
		power: 412.5,
		today: 1.86,
		energy: 1284.312,
		temperature: 38.2,
		rated: 800,
		limit: 600,
		limitState: 'ok'
	}),
	story('Asleep', { online: false, power: 0, energy: 1284.312, limitState: 'ok' })
] satisfies Story[];
