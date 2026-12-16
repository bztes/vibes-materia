/**
 * Emails from Materia itself (sign-in links, confirmation codes), sent through the mail server
 * set under Admin → Settings. Without one, or when sending fails, secrets go to the log so an
 * admin can always get in.
 */
import type { Channel } from '@bztes/vibes-pwdless/server';
import { createTransport, type Transporter } from 'nodemailer';
import { getSetting, type SmtpSettings } from './settings.ts';

type Recipient = { email: string; name: string };

const smtpOptions = (c: SmtpSettings) => ({
	host: c.host,
	port: c.port,
	secure: c.secure,
	// with a login, STARTTLS is a must: the password never goes out in clear text
	requireTLS: !c.secure && !!c.username,
	auth: c.username ? { user: c.username, pass: c.password ?? '' } : undefined,
	connectionTimeout: 15_000
});

/** A one-off connection, e.g. to test settings before saving them. */
export const smtpTransport = (c: SmtpSettings) => createTransport(smtpOptions(c));

/**
 * How a secret is delivered. Depends only on the settings, so the answer can't reveal whether an
 * account exists.
 */
export const delivery = async (): Promise<Channel> =>
	(await getSetting('smtp')) ? 'email' : 'log';

/** Emails a user a secret. Without a mail server or when sending fails, `logLine` goes to the log. */
export async function mailSecret(
	to: Recipient,
	subject: string,
	text: string,
	logLine: string
): Promise<Channel> {
	if (await send(to, subject, text)) return 'email';
	console.log(logLine);
	return 'log';
}

/** Tells the old address that the account's email was changed (best effort). */
export async function mailEmailChanged(to: Recipient, newEmail: string) {
	await send(
		to,
		'Your email address was changed',
		`the email address of your Materia account was changed to ${newEmail}. Sign-in links now go there.\n\nIf this wasn't you, ask an admin to check your account.`
	);
}

/** Reused while the settings stay the same, so the connection is too. */
let pooled: { key: string; transport: Transporter } | undefined;

function transportFor(c: SmtpSettings) {
	const key = JSON.stringify(c);
	if (pooled?.key !== key) {
		pooled?.transport.close();
		pooled = { key, transport: createTransport({ ...smtpOptions(c), pool: true }) };
	}
	return pooled.transport;
}

async function send(to: Recipient, subject: string, text: string) {
	const c = await getSetting('smtp');
	if (!c) return false;
	try {
		await transportFor(c).sendMail({
			from: c.from,
			to: to.email,
			subject: `[Materia] ${subject}`,
			text: `Hi ${to.name || to.email},\n\n${text}\n\n— Materia`
		});
		return true;
	} catch (e) {
		console.error('Could not send email:', e);
		return false;
	}
}
