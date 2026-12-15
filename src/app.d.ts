import type { SessionUser } from '#lib/server/auth.ts';

declare global {
	namespace App {
		interface Locals {
			user?: SessionUser;
		}
	}
}

export {};
