import { describe, expect, it } from 'vitest';
import { assemble } from './assemble';
import { deviceSettingsSchema, secretKeys } from './device-settings';
import { addPeripheral, createConfig, enableFeature, resolve } from './engine';
import { generate } from './generate';

describe('device settings', () => {
	it('lists per-device fields of what the firmware runs, plus hostname and updates', () => {
		const hub = createConfig('hub', 'Hub');
		const groups = deviceSettingsSchema(resolve(hub), { pull: true });
		const platform = groups.filter((g) => g.ns === 'espm');
		expect(platform.map((g) => [g.name, g.fields.map((f) => f.key)])).toEqual([
			['Network', ['host']],
			['App URL', ['app_url']],
			['Updates', ['pull', 'interval']]
		]);
		const wifi = groups.find((g) => g.ns === 'f.wifi')!;
		expect(wifi.fields.map((f) => f.key)).toEqual(['ssid', 'password', 'powerSave']);
		expect(wifi.fields.find((f) => f.key === 'password')?.secret).toBe(true);
		// Plain JSON for the web interface.
		expect(JSON.parse(JSON.stringify(groups))).toEqual(groups);
		expect(secretKeys(groups)).toContain(';f.wifi/password;');
	});

	it('leaves out update settings when the device does not pull', () => {
		const dev = createConfig('device', 'Sensor');
		const groups = deviceSettingsSchema(resolve(dev), { pull: false });
		expect(
			groups.filter((g) => g.ns === 'espm').flatMap((g) => g.fields.map((f) => f.key))
		).toEqual(['host', 'app_url']);
	});

	it('has peripherals as groups of their own', () => {
		const dev = createConfig('device', 'Sensor');
		addPeripheral(dev, 'climate-sensor');
		const uid = dev.peripherals[0].uid;
		const groups = deviceSettingsSchema(resolve(dev), { pull: false });
		const climate = groups.find((g) => g.ns === `p.${uid}`)!;
		expect(climate.fields.map((f) => f.key)).toContain('interval');
	});

	it('puts the widget on the admin page and the secrets into the firmware', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'admin-ui');
		const a = assemble(hub, { version: 1, buildId: 'b1' });
		expect(a.widgets.map((w) => w.file)).toContain('SettingsWidget.svelte');
		expect(a.api.some((r) => r.method === 'POST' && r.path === '/api/v1/config')).toBe(true);
		const [main] = generate(a, (ref) => `// ${ref.dir}/${ref.file}`, 1);
		expect(main.files['main/espm_config.h']).toMatch(
			/#define ESPM_CFG_SECRETS ".*f\.wifi\/password;/
		);
		expect(main.files['main/espm_config.h']).toMatch(/#define ESPM_CFG_EDITABLE ".*;espm\/host;/);
	});
});
