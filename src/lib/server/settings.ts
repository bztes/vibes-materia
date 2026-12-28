import { eq } from 'drizzle-orm';
import { db } from './db/index.ts';
import { setting } from './db/schema.ts';

/** Mail server for Materia's own emails (sign-in links, confirmation codes). */
export interface SmtpSettings {
	host: string;
	port: number;
	/** TLS from the start (port 465); otherwise STARTTLS when the server offers it. */
	secure: boolean;
	username?: string;
	password?: string;
	from: string;
}

/** Every setting with its default, used until an admin changes it. */
const defaults = {
	/** Anyone can create an account (always possible while there is no user). */
	signUpEnabled: false,
	/** URL devices use to reach the app (default: the origin a build was started from). */
	publicUrl: '',
	/** None: sign-in links and confirmation codes go to the server log. */
	smtp: null as SmtpSettings | null
};

export type Settings = typeof defaults;

export async function getSetting<K extends keyof Settings>(key: K): Promise<Settings[K]> {
	const [row] = await db.select({ value: setting.value }).from(setting).where(eq(setting.key, key));
	return row ? (row.value as Settings[K]) : defaults[key];
}

export async function setSetting<K extends keyof Settings>(key: K, value: Settings[K]) {
	if (value === null) {
		// removed: back to the default
		await db.delete(setting).where(eq(setting.key, key));
		return;
	}
	await db
		.insert(setting)
		.values({ key, value })
		.onConflictDoUpdate({ target: setting.key, set: { value } });
}
