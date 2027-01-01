import { describe, expect, it } from 'vitest';
import { assemble } from './assemble';
import { addPeripheral, createConfig, enableFeature, normalize, resolve, setBoard } from './engine';
import { normalizeDevice } from './device';
import { generate, partitionTable } from './generate';
import { manualPairingCode, qrPayload } from './matter';
import { boards, features, peripherals } from './registry';
import {
	fittingBoards,
	hasErrors,
	noBoardFor,
	slotRequirements,
	validate,
	validateDevice
} from './validate';
import { checkEndpoint } from '#sdk/matter';
import { uiSpec } from '#lib/server/builds/device-ui.ts';

const errors = (config: ReturnType<typeof createConfig>) =>
	validate(config).filter((i) => i.severity === 'error');

describe('registry', () => {
	it('discovers boards, features and peripherals from plugins/', () => {
		expect(boards.all().length).toBeGreaterThan(10);
		expect(features.has('wifi')).toBe(true);
		expect(features.has('thread-border-router')).toBe(true);
		expect(peripherals.has('relay')).toBe(true);
		expect(peripherals.get('panasonic-heatpump').dir).toBe(
			'plugins/peripherals/panasonic-heatpump'
		);
	});

	it('has peripherals whose Matter endpoints match their device types', () => {
		for (const peripheral of peripherals.all()) {
			expect(peripheral.matter.endpoints.length, peripheral.id).toBeGreaterThan(0);
			expect(peripheral.matter.endpoints.flatMap(checkEndpoint), peripheral.id).toEqual([]);
		}
	});
});

describe('matter device types', () => {
	it('flags missing required clusters and unknown types', () => {
		expect(checkEndpoint({ deviceType: 0x0101, clusters: [0x0006] })).toEqual([
			'Dimmable Light requires the Level Control cluster'
		]);
		expect(checkEndpoint({ deviceType: 0x0101, clusters: [0x0006, 0x0008] })).toEqual([]);
		// @ts-expect-error not a known device type
		expect(checkEndpoint({ deviceType: 0x7777, clusters: [] })).toEqual([
			'unknown device type 0x7777'
		]);
	});
});

describe('matter onboarding', () => {
	it('computes the manual pairing code of the spec example', () => {
		expect(manualPairingCode(3840, 20202021)).toBe('3497-011-2332');
	});
	it('encodes the QR payload of the CHIP test device', () => {
		expect(qrPayload(0xfff1, 0x8000, 3840, 20202021, 2)).toBe('MT:Y.K9042C00KA0648G00');
	});
});

describe('hub', () => {
	it('starts with working defaults', () => {
		const hub = createConfig('hub', 'Hub');
		hub.features.wifi.ssid = 'Home';
		hub.features.wifi.password = 'secret123';
		expect(Object.keys(hub.features)).toEqual(
			expect.arrayContaining(['wifi', 'matter-controller', 'admin-ui'])
		);
		expect(errors(hub)).toEqual([]);
	});

	it('has the dashboard as an option of the Matter controller', () => {
		const hub = createConfig('hub', 'Hub');
		const pages = (h: typeof hub) =>
			assemble(h, { version: 1, buildId: 'b1' }).pages.map((p) => p.id);
		expect(hub.features['matter-controller'].dashboard).toBe(true);
		expect(pages(hub)).toEqual(['dashboard', 'settings']);
		hub.features['matter-controller'].dashboard = false;
		expect(pages(hub)).toEqual(['settings']);
	});

	it('adds automations with a page for every account and scenes to the dashboard', () => {
		const hub = createConfig('hub', 'Hub');
		hub.features['matter-controller'].automations = true;
		const a = assemble(hub, { version: 1, buildId: 'b1' });
		expect(a.pages.map((p) => p.id)).toEqual(['dashboard', 'automations', 'settings']);
		const shown = (page: string) =>
			a.widgets.filter((w) => w.page === page && w.access === 'account').map((w) => w.file);
		// One widget, no tabs: it opens each kind's list itself.
		expect(shown('automations')).toEqual(['automations/AutomationsWidget.svelte']);
		expect(a.widgets.find((w) => w.page === 'automations')?.tab).toBeUndefined();
		// Scenes are in the dashboard's groups, not on a page of their own.
		expect(a.widgets.find((w) => w.file === 'dashboard/DashboardWidget.svelte')?.props).toEqual({
			scenes: true
		});
		hub.features['matter-controller'].dashboard = false;
		const b = assemble(hub, { version: 1, buildId: 'b1' });
		expect(b.pages.map((p) => p.id)).toEqual(['automations', 'settings']);
		const [main] = generate(a, (ref) => `// ${ref.dir}/${ref.file}`, 1);
		const config = main.files['main/espm_config.h'];
		expect(config).toContain('#define ESPM_CTRL_AUTOMATIONS 1');
		expect(config).toMatch(/#define ESPM_CTRL_TZ \(espm_cfg_str\(.*"timezone"/);
		expect(main.files['main/CMakeLists.txt']).toContain('"espm_scenes.cpp"');
		expect(main.files['main/CMakeLists.txt']).toContain('"espm_time.cpp"');
		expect(main.files['main/app_main.cpp']).toContain('espm_time_sync(ESPM_CTRL_NTP);');
	});

	it('gives accounts the capabilities of the enabled features, a bit each per build', () => {
		const hub = createConfig('hub', 'Hub');
		const names = () => assemble(hub).capabilities.map((c) => c.name);
		expect(names()).toEqual(['admin', 'devices']);
		hub.features['matter-controller'].automations = true;
		expect(names()).toEqual(['admin', 'devices', 'scenes', 'automations']);
		const a = assemble(hub);
		const header = generate(a, (ref) => `// ${ref.dir}/${ref.file}`, 1)[0].files[
			'main/espm_caps.h'
		];
		expect(header).toContain('#define ESPM_CAP_ADMIN (1u << 0)');
		expect(header).toContain('#define ESPM_CAP_AUTOMATIONS (1u << 3)');
		expect(header).toContain('#define ESPM_CAP_ALL 0xfu');
		expect(header).toContain(
			`#define ESPM_CAP_TABLE {{"admin", 0}, {"devices", 'n'}, {"scenes", 's'}, {"automations", 'r'}}`
		);
		expect(uiSpec(a).capabilities.map((c) => c.name)).toEqual(names());
	});

	it('puts value targets of plugins into the web interface', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'history');
		const a = assemble(hub, { version: 1, buildId: 'b1' });
		expect(a.valueTargets.map((x) => x.file)).toEqual(['value-target.ts']);
		expect(uiSpec(a).valueTargets).toEqual([
			{ module: 'plugins/features/history/ui/value-target.ts' }
		]);
	});

	it('is only a Matter controller, no Matter device', () => {
		const build = { version: 1, buildId: 'b1' };
		const hub = createConfig('hub', 'Hub');
		hub.features.wifi.ssid = 'Home';
		hub.features.wifi.password = 'secret123';
		expect(errors(hub)).toEqual([]);
		const a = assemble(hub, build);
		const [main] = generate(a, (ref) => `// ${ref.dir}/${ref.file}`, 1);
		expect(main.files['sdkconfig.defaults']).toContain(
			'# CONFIG_ESP_MATTER_ENABLE_MATTER_SERVER is not set'
		);
		expect(main.files['sdkconfig.defaults']).toContain('# CONFIG_ENABLE_WIFI_AP is not set');
		expect(main.files['main/espm_config.h']).toContain('#define ESPM_MATTER_SERVER 0');
		expect(a.widgets.map((w) => w.file)).not.toContain('MatterWidget.svelte');
		expect(a.api.some((r) => r.path.startsWith('/api/v1/matter'))).toBe(false);

		const dev = createConfig('device', 'Sensor');
		addPeripheral(dev, 'climate-sensor');
		enableFeature(dev, 'admin-ui');
		const d = assemble(dev, build);
		expect(d.widgets.map((w) => w.file)).toContain('MatterWidget.svelte');
		expect(d.api.some((r) => r.path === '/api/v1/matter')).toBe(true);
	});

	it('adds a radio board with the border router and wires it', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'thread-border-router');
		const r = resolve(hub);
		expect(r.slots.map((s) => s.id)).toEqual(['main', 'radio']);
		const tbr = hub.features['thread-border-router'];
		expect(Number(tbr.hostTx)).toBeGreaterThanOrEqual(0);
		expect(tbr.hostTx).not.toBe(tbr.hostRx);
		// Espressif's border router wiring on the S3: TX 18 → radio RX 23, RX 17 ← radio TX 24.
		expect([tbr.hostTx, tbr.hostRx]).toEqual([18, 17]);
		const a = assemble(hub);
		expect(a.wires.length).toBeGreaterThanOrEqual(4);
		expect(a.firmware.find((f) => f.slot.id === 'radio')?.sources.map((s) => s.file)).toContain(
			'espm_rcp.c'
		);
	});

	it('flashes the radio over the wires', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'thread-border-router');
		const tbr = hub.features['thread-border-router'];
		// The radio's UART is on the pins its ROM listens on in download mode (H2: TX 24, RX 23).
		expect([tbr.radioTx, tbr.radioRx]).toEqual([24, 23]);
		expect(Number(tbr.hostTrigger)).toBeGreaterThanOrEqual(0);
		// The SuperMini has BOOT (GPIO9) on its header: the trigger goes there, without a warning.
		expect(tbr.radioTrigger).toBe(9);
		expect(validate(hub).filter((i) => i.field === 'radioTrigger')).toEqual([]);
		expect(errors(hub)).toEqual([]);

		const a = assemble(hub);
		const radio = a.firmware.find((f) => f.slot.id === 'radio')!;
		expect(radio.sources.map((s) => s.file)).toContain('espm_slotboot.c');
		expect(radio.defines.ESPM_SLOTBOOT_TRIGGER).toBe(tbr.radioTrigger);
		expect(a.wires.some((w) => w.label.startsWith('Update trigger'))).toBe(true);

		const main = a.firmware.find((f) => f.slot.id === 'main')!;
		expect(main.defines.ESPM_SLOTFLASH).toBe(true);
		expect(a.api.some((r) => r.path === '/api/v1/slots')).toBe(true);

		// The hub carries the radio's firmware: the build makes it first and embeds it.
		const generated = generate(a, () => '');
		const mainProject = generated.find((g) => g.slot === 'main')!;
		expect(mainProject.files['main/CMakeLists.txt']).toContain('"slot_radio.bin"');
		expect(mainProject.embeds).toEqual([{ slot: 'radio', file: 'slot_radio.bin' }]);
		const table = mainProject.files['main/espm_slots.c'];
		expect(table).toContain('.image = _binary_slot_radio_bin_start');
		expect(table).toContain('.trigger = ' + tbr.hostTrigger);
		expect(table).toContain('.force_reg = 0x600b1034');
		expect(table).toContain('.app_offset = 0x20000');
		expect(generated.find((g) => g.slot === 'radio')?.wired).toBe(true);
	});

	it('moves the radio UART to UART0 when the radio board changes', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'thread-border-router');
		setBoard(hub, 'radio', 'waveshare-esp32-h2-zero');
		const tbr = hub.features['thread-border-router'];
		// No BOOT pin on the H2-Zero's header: any free GPIO.
		expect([tbr.radioTx, tbr.radioRx]).toEqual([24, 23]);
		expect(tbr.radioTrigger).not.toBe(9);
		expect(Number(tbr.radioTrigger)).toBeGreaterThanOrEqual(0);
		expect(errors(hub)).toEqual([]);

		setBoard(hub, 'radio', 'esp32-c6-devkitc-1');
		expect([tbr.radioTx, tbr.radioRx]).toEqual([16, 17]);
		expect(errors(hub)).toEqual([]);

		tbr.radioTx = 5;
		expect(errors(hub).some((i) => i.field === 'radioTx' && i.message.includes('UART0'))).toBe(
			true
		);
	});

	it('needs an uplink', () => {
		const hub = createConfig('hub', 'Hub');
		delete hub.features.wifi;
		expect(errors(hub).some((i) => i.message.includes('uplink'))).toBe(true);
	});

	it('rejects a radio board without 802.15.4', () => {
		const hub = createConfig('hub', 'Hub');
		enableFeature(hub, 'thread-border-router');
		setBoard(hub, 'radio', 'esp32-c3-supermini');
		expect(errors(hub).some((i) => i.scope === 'board:radio')).toBe(true);
	});
});

describe('device', () => {
	it('can not use Wi-Fi on an H2', () => {
		const dev = createConfig('device', 'Sensor');
		enableFeature(dev, 'wifi');
		dev.boards.main = 'esp32-h2-supermini';
		expect(errors(dev).some((i) => i.scope === 'feature:wifi')).toBe(true);
		// Switching the board picks a transport it supports.
		setBoard(dev, 'main', 'esp32-h2-supermini');
		expect(dev.features.wifi).toBeUndefined();
		expect(dev.features.thread).toBeDefined();
		expect(errors(dev).some((i) => i.scope === 'feature:wifi')).toBe(false);
	});

	it('assigns free pins and lets I2C sensors share a bus', () => {
		const dev = createConfig('device', 'Multi');
		const a = addPeripheral(dev, 'climate-sensor');
		const b = addPeripheral(dev, 'climate-sensor');
		b.settings.model = 'sht3x-b';
		const relay = addPeripheral(dev, 'relay');
		expect(a.settings.sda).toBe(b.settings.sda);
		expect(relay.settings.gpio).not.toBe(a.settings.sda);
		expect(relay.settings.gpio).not.toBe(a.settings.scl);
		expect(errors(dev)).toEqual([]);
	});

	it('reports pin conflicts and input-only pins', () => {
		const dev = createConfig('device', 'Bad');
		setBoard(dev, 'main', 'esp32-devkitc');
		const r1 = addPeripheral(dev, 'relay');
		const r2 = addPeripheral(dev, 'relay');
		r2.settings.gpio = r1.settings.gpio;
		expect(errors(dev).some((i) => i.message.includes('already used'))).toBe(true);
		r2.settings.gpio = 34;
		expect(errors(dev).some((i) => i.message.includes('input only'))).toBe(true);
		r2.settings.gpio = 6;
		expect(errors(dev).some((i) => i.message.includes('flash'))).toBe(true);
	});

	it('rejects an ESP32-S2 (no Matter)', () => {
		const dev = createConfig('device', 'S2');
		setBoard(dev, 'main', 'generic-esp32-s2-mini');
		expect(hasErrors(validate(dev))).toBe(true);
	});

	it('generates an ESP-IDF project with every peripheral', () => {
		const dev = createConfig('device', 'Living room');
		addPeripheral(dev, 'relay', 'Lamp');
		addPeripheral(dev, 'climate-sensor');
		enableFeature(dev, 'admin-ui');
		const a = assemble(dev, { version: 7, buildId: 'b1' });
		const [main] = generate(a, (ref) => `// ${ref.dir}/${ref.file}`, 7);
		expect(main.files['main/app_main.cpp']).toContain('espm_relay_add({"');
		expect(main.files['main/app_main.cpp']).toContain('espm_climate_add(');
		expect(main.files['main/CMakeLists.txt']).toContain('espm_relay.cpp');
		expect(main.files['main/espm_config.h']).toContain('#define ESPM_FW_VERSION 7');
		expect(main.files['main/espm_config.h']).toContain('#define ESPM_MATTER_OTA 1');
		expect(main.files['sdkconfig.defaults']).toContain('CONFIG_ENABLE_OTA_REQUESTOR=y');
		expect(main.files['sdkconfig.defaults']).toContain('CONFIG_IDF_TARGET="esp32c6"');
		expect(main.needsUi).toBe(true);
		expect(main.files['main/CMakeLists.txt']).toContain('EMBED_FILES "ui.html.gz" "ui_icon.png"');
		expect(a.api.some((r) => r.path.startsWith('/api/v1/peripherals/'))).toBe(true);
	});

	it('reads smart meters over any interface', () => {
		const dev = createConfig('device', 'Meter');
		const meter = addPeripheral(dev, 'smart-meter', 'Main');
		expect(meter.settings.rx).toBeGreaterThanOrEqual(0);
		for (const source of ['pulse', 'ir', 'p1', 'mbus', 'tic']) {
			meter.settings.source = source;
			expect(hasErrors(validate(dev)), source).toBe(false);
			const a = assemble(dev);
			const [main] = generate(a, (ref) => `// ${ref.file}`);
			expect(main.files['main/app_main.cpp']).toContain(`, ESPM_METER_${source.toUpperCase()}, `);
			// Every wire ends at a pin of a part or the board.
			const parts = new Map(a.parts.map((p) => [`part:${p.id}`, p]));
			for (const end of a.wires.flatMap((w) => [w.from, w.to])) {
				const part = parts.get(end.node);
				if (!part) expect(end.node).toBe('slot:main');
				else expect([...part.pins, ...(part.outer ?? [])].map((p) => p.label)).toContain(end.pin);
			}
		}
	});

	it('reads a Hoymiles inverter: the radio is the firmware’s, the serial number the device’s', () => {
		const dev = createConfig('device', 'Solar');
		const inverter = addPeripheral(dev, 'hoymiles-inverter');
		// Its power limit is set on the device's admin page.
		expect(Object.keys(dev.features)).toContain('admin-ui');
		expect(assemble(dev).widgets.map((w) => w.file)).toContain('InverterWidget.svelte');
		expect(inverter.settings).not.toHaveProperty('serial');

		const scope = `peripheral:${inverter.uid}`;
		const serialErrors = (serial: string) =>
			validateDevice(
				dev,
				normalizeDevice({ plugins: { [scope]: { serial } } }, dev),
				'Roof'
			).filter((i) => i.scope === scope && i.field === 'serial');
		for (const [radio, part, fits, other] of [
			['nrf24', 'nRF24L01+ module', ['116180000000', '282180000000'], '116480000000'],
			['cmt2300', 'CMT2300A module', ['116480000000', '138280000000'], '116180000000']
		] as const) {
			inverter.settings.radio = radio;
			expect(errors(dev), radio).toEqual([]);
			const a = assemble(dev);
			expect(a.parts.map((p) => p.name)).toContain(part);
			const [main] = generate(a, (ref) => `// ${ref.file}`);
			expect(main.files['main/app_main.cpp']).toContain(
				`espm_cfg_str("p.${inverter.uid}", "serial", ""), ${radio === 'cmt2300'}, {`
			);
			for (const serial of fits) expect(serialErrors(serial), serial).toEqual([]);
			for (const serial of ['', other, '11618000000', '999980000000', '1161 8000 0000'])
				expect(serialErrors(serial), serial).toHaveLength(1);
		}
	});

	it('gets its updates over Matter on Thread', () => {
		const dev = createConfig('device', 'Thread sensor');
		setBoard(dev, 'main', 'esp32-h2-supermini');
		enableFeature(dev, 'thread');
		addPeripheral(dev, 'contact-sensor');
		const a = assemble(dev);
		const defines = a.firmware[0].defines;
		expect(defines).toMatchObject({
			ESPM_MATTER_OTA: true,
			ESPM_UPDATE_PULL: false,
			ESPM_VIA_HUB: true
		});
	});
});

describe('normalize', () => {
	it('survives garbage', () => {
		const c = normalize({
			kind: 'nope',
			boards: 5,
			peripherals: [{ peripheral: 'relay', uid: '../x' }, null]
		});
		expect(c.kind).toBe('device');
		expect(c.peripherals).toHaveLength(1);
		expect(c.peripherals[0].uid).toMatch(/^[a-z0-9]+$/);
	});
});

describe('partitions', () => {
	it('fits two OTA slots and the device configuration into 4 MB', () => {
		const a = assemble(createConfig('device', 'X'));
		const table = partitionTable(a.firmware[0]);
		expect(table).toContain('ota_0, app, ota_0, 0x20000,');
		expect(table).toContain('ota_1');
		expect(table).toContain('espm_cfg, data, nvs, 0x18000, 0x4000,');
		const [main] = generate(a, () => '');
		expect(main.configPartition).toEqual({ offset: 0x18000, size: 0x4000 });
	});
});

describe('fitting boards', () => {
	const fit = (config: ReturnType<typeof createConfig>, slot = 'main') => {
		const r = resolve(config);
		return fittingBoards(slotRequirements(r, slot), r.slot(slot).framework).map((b) => b.id);
	};

	it('lists only boards that run every feature', () => {
		const config = createConfig('device');
		expect(fit(config)).toContain('esp32-s3-devkitc-1');
		enableFeature(config, 'thread');
		expect(fit(config)).toContain('esp32-h2-supermini');
		expect(fit(config)).not.toContain('esp32-s3-devkitc-1');
	});

	it('lists boards per slot a feature brings', () => {
		const config = createConfig('hub');
		enableFeature(config, 'thread-border-router');
		expect(fit(config, 'radio')).toContain('esp32-h2-supermini');
		expect(fit(config, 'radio')).not.toContain('esp32-s3-devkitc-1');
	});

	it('blocks a feature only when no board runs it with the rest', () => {
		const hub = resolve(createConfig('hub'));
		// Replaces Wi-Fi: the P4 has Ethernet and PSRAM.
		expect(noBoardFor(hub, features.get('ethernet'))).toBeUndefined();
		// Thread on a hub board: no Thread chip has PSRAM.
		expect(
			noBoardFor(hub, { name: 'x', requires: { capabilities: ['ieee802154'] } })
		).toBeDefined();
	});
});
