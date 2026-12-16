import type { AuthLocals } from '@bztes/vibes-pwdless/server';
import type { SessionUser } from '#lib/server/auth.ts';

declare global {
	namespace App {
		// eslint-disable-next-line @typescript-eslint/no-empty-object-type
		interface Locals extends AuthLocals<SessionUser> {}
	}
}

export {};
