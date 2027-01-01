/**
 * Builds the device web interface: the SvelteKit app in `device-ui/` with a `device.ts` that has the
 * pages and widgets of a device, as one gzipped HTML file, which the firmware embeds together with
 * the app icon (`UI_FILES`).
 */
import { execFile } from 'node:child_process';
import fs from 'node:fs/promises';
import path from 'node:path';
import { promisify } from 'node:util';
import { gzipSync } from 'node:zlib';
import type { Device } from '#device-ui/lib/types.ts';
import type { Assembly } from '#lib/core/assemble.ts';
import type { UI_FILES } from '#lib/core/generate.ts';
import type { CapabilityDef, UiPage, UiWidget } from '#sdk/types.ts';

type Log = (line: string) => void;

const APP = path.resolve('device-ui');

export interface UiSpec {
	device: Device;
	pages: Omit<UiPage, 'order'>[];
	widgets: (Omit<UiWidget, 'file' | 'order' | 'props'> & {
		props: Record<string, unknown>;
		module: string;
	})[];
	spotItems: { spot: string; module: string }[];
	valueTargets: { module: string }[];
	capabilities: CapabilityDef[];
}

export function uiSpec(a: Assembly): UiSpec {
	return {
		device: { name: a.resolved.config.name, kind: a.resolved.config.kind },
		// eslint-disable-next-line @typescript-eslint/no-unused-vars -- dropped from the spec
		pages: a.pages.map(({ order, by, ...p }) => p),
		// eslint-disable-next-line @typescript-eslint/no-unused-vars -- dropped from the spec
		widgets: a.widgets.map(({ dir, file, order, by, ...w }) => ({
			...w,
			props: w.props ?? {},
			module: `${dir}/ui/${file}`
		})),
		spotItems: a.spotItems.map((x) => ({ spot: x.spot, module: `${x.dir}/ui/${x.file}` })),
		valueTargets: a.valueTargets.map((x) => ({ module: `${x.dir}/ui/${x.file}` })),
		capabilities: a.capabilities.map(({ name, label, description }) => ({
			name,
			label,
			description
		}))
	};
}

/** `device-ui/src/device.ts` of a device. */
function deviceModule(spec: UiSpec): string {
	const parts = [...spec.widgets, ...spec.spotItems, ...spec.valueTargets];
	const modules = [...new Set(parts.map((p) => p.module))];
	const icons = [...new Set(spec.pages.flatMap((p) => (p.icon ? [p.icon] : [])))].filter((i) =>
		/^[a-z0-9-]+$/.test(i)
	);
	const json = JSON.stringify;
	const mod = (m: string) => `W${modules.indexOf(m)}`;
	const list = (items: string[]) => `[${items.join(',\n')}]`;
	const widgets = (page: string) =>
		spec.widgets
			.filter((w) => w.page === page)
			.map(({ module, ...w }) => `{ ...${json(w)}, component: ${mod(module)} }`);
	return `// Generated – the pages and widgets of the device.
import { registerCapabilities, registerSpotItems, registerValueTargets } from '#sdk/device-ui';
${modules.map((m) => `import ${mod(m)} from '../../${m}';`).join('\n')}
${icons.map((i, n) => `import I${n} from '@lucide/svelte/icons/${i}';`).join('\n')}

registerCapabilities(${json(spec.capabilities)});
registerSpotItems(${list(
		spec.spotItems.map((s) => `{ spot: ${json(s.spot)}, component: ${mod(s.module)} }`)
	)});
registerValueTargets(${list(spec.valueTargets.map((t) => mod(t.module)))});

export const device = ${json(spec.device)};

export const pages = ${list(
		spec.pages.map(({ icon, ...p }) => {
			const at = icon ? icons.indexOf(icon) : -1;
			return `{ ...${json(p)}${at < 0 ? '' : `, icon: I${at}`}, widgets: ${list(widgets(p.id))} }`;
		})
	)};
`;
}

/** The web interface of a device's firmware. */
export async function buildDeviceUi(
	spec: UiSpec,
	log: Log
): Promise<Record<(typeof UI_FILES)[number], Buffer>> {
	log(
		`Building web interface: ${spec.pages.map((p) => p.title).join(', ')} (${spec.widgets.length} widgets)`
	);
	const started = Date.now();
	await fs.mkdir(path.join(APP, '.svelte-kit'), { recursive: true });
	const dir = await fs.mkdtemp(path.join(APP, '.svelte-kit/build-'));
	try {
		await fs.writeFile(path.join(dir, 'device.ts'), deviceModule(spec));
		// A process of its own: SvelteKit works relative to the current directory. Builds may run at the
		// same time, each has its own folder: Vite's lock is not needed.
		await promisify(execFile)(
			process.execPath,
			[path.resolve('node_modules/vite/bin/vite.js'), 'build', '--bypass-lock'],
			{
				cwd: APP,
				env: { ...process.env, NODE_ENV: 'production', BUILD_DIR: path.relative(APP, dir) },
				maxBuffer: 16 * 1024 * 1024
			}
		).catch((e: { stdout?: string; stderr?: string }) => {
			throw new Error(`Building the web interface failed:\n${e.stderr || e.stdout || e}`);
		});
		const html = await fs.readFile(path.join(dir, 'site/index.html'));
		const gz = gzipSync(html, { level: 9 });
		log(
			`Web interface built in ${((Date.now() - started) / 1000).toFixed(1)} s (${(html.length / 1024).toFixed(0)} KB, ${(gz.length / 1024).toFixed(0)} KB gzipped)`
		);
		return { 'ui.html.gz': gz, 'ui_icon.png': await fs.readFile(path.join(dir, 'site/icon.png')) };
	} finally {
		await fs.rm(dir, { recursive: true, force: true });
	}
}
