// Browser side of passkeys: readable errors and a default name.

/** A message for a failed passkey ceremony, or null when the user just cancelled. */
export function passkeyError(e: unknown): string | null {
	const err = e as { name?: string; code?: string; message?: string; body?: { message?: string } };
	if (err.body?.message) return err.body.message;
	if (err.name === 'AbortError' || err.code === 'ERROR_CEREMONY_ABORTED') return null;
	// cancelled, timed out, or no passkey picked: the browser can't tell us which
	if (err.name === 'NotAllowedError') return null;
	if (err.code === 'ERROR_AUTHENTICATOR_PREVIOUSLY_REGISTERED')
		return 'This device already has a passkey for your account.';
	if (err.code === 'ERROR_AUTHENTICATOR_MISSING_USER_VERIFICATION_SUPPORT')
		return 'This device cannot check a fingerprint, face or PIN.';
	return err.message || 'That did not work';
}

/** "Chrome on macOS" and the like, as a starting point for the passkey's name. */
export function guessDeviceName() {
	const ua = navigator.userAgent;
	const os = /iPhone|iPad/.test(ua)
		? 'iOS'
		: /Android/.test(ua)
			? 'Android'
			: /Mac OS X/.test(ua)
				? 'macOS'
				: /Windows/.test(ua)
					? 'Windows'
					: /Linux/.test(ua)
						? 'Linux'
						: '';
	const browser = /Edg\//.test(ua)
		? 'Edge'
		: /Firefox\//.test(ua)
			? 'Firefox'
			: /Chrome\//.test(ua)
				? 'Chrome'
				: /Safari\//.test(ua)
					? 'Safari'
					: '';
	return [browser, os].filter(Boolean).join(' on ') || 'Passkey';
}
