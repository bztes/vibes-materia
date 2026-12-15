import { building, dev } from '$app/env';
import { defineEnvVars } from '@sveltejs/kit/env';

const optional = (value: string | undefined) => (value && value.trim() ? value.trim() : undefined);

export const variables = defineEnvVars({
	DATA_DIR: {
		description: 'Directory for the SQLite database and firmware artifacts. Default `./data`.',
		schema: (value) => optional(value) ?? './data'
	},
	ORIGIN: {
		description:
			'Required. URL the app is opened with, e.g. http://server:3000. Sign-in links and passkeys use it, form checks too.',
		// never taken from the Host header: sign-in links must not point elsewhere. Optional for `pnpm dev` and the build.
		schema: (value) => {
			const origin = optional(value);
			if (!origin) {
				if (building || dev) return undefined;
				throw new Error(
					'ORIGIN is required: the URL Materia is opened with, e.g. http://server:3000'
				);
			}
			if (!URL.canParse(origin)) throw new Error(`ORIGIN must be a URL: ${origin}`);
			return new URL(origin).origin;
		}
	}
});
