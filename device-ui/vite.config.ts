import { readFile } from 'node:fs/promises';
import path from 'node:path';
import adapter from '@sveltejs/adapter-static';
import { sveltekit } from '@sveltejs/kit/vite';
import tailwindcss from '@tailwindcss/vite';
import { defineConfig, type Plugin } from 'vite';

/** Of a firmware build: the folder with its `device.ts`, where everything it writes goes, too. */
const { BUILD_DIR } = process.env;

/** `src/device.ts` is the one in `dir`. */
const deviceModule = (dir: string): Plugin => ({
	name: 'device-module',
	enforce: 'pre',
	load: (id) =>
		id === path.resolve(import.meta.dirname, 'src/device.ts')
			? readFile(path.join(dir, 'device.ts'), 'utf8')
			: undefined
});

/**
 * The web interface a device serves itself: a single page app (hash routes) in one HTML file, which
 * the firmware embeds. `src/device.ts` says which pages and widgets there are: here those of the
 * previews, a firmware build has its own (src/lib/server/builds/device-ui.ts).
 */
export default defineConfig({
	plugins: [
		BUILD_DIR ? deviceModule(BUILD_DIR) : undefined,
		tailwindcss(),
		sveltekit({
			compilerOptions: {
				runes: ({ filename }) =>
					filename.split(/[/\\]/).includes('node_modules') ? undefined : true
			},
			outDir: BUILD_DIR,
			adapter: adapter({ fallback: 'index.html', pages: BUILD_DIR && `${BUILD_DIR}/site` }),
			router: { type: 'hash' },
			output: { bundleStrategy: 'inline' },
			// The device has no `version.json` to ask for.
			version: { pollInterval: 0 }
		})
	],
	// SvelteKit analyses a server build, too: with Svelte components from packages compiled.
	ssr: { noExternal: true },
	build: { target: 'es2020', assetsInlineLimit: Number.MAX_SAFE_INTEGER },
	// The shared components and the plugins' widgets are outside of this folder.
	server: { host: true, port: 5174, fs: { allow: ['..'] } }
});
