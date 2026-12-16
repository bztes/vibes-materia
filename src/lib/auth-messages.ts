import type { ClientMessages } from '@bztes/vibes-pwdless/client';

/** The package's client texts, in Materia's words ("account", not "login"). */
export const authMessages: Partial<ClientMessages> = {
	unknownPasskey: 'This passkey was removed from your account. Use a sign-in link.',
	alreadyRegistered: 'This device already has a passkey for your account.'
};
