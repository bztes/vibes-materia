/** A login link of a hub account, as the hub returns it (`/api/v1/auth/links`). It works once. */
export interface LoginToken {
	token: string;
	/** Seconds. */
	expiresIn: number;
}

/**
 * The address to open: on this page's own origin, where the login will count. The token is in the
 * hash, which browsers don't send, so link previews of messengers don't use it up.
 */
export const loginUrl = (token: string) =>
	`${location.origin}${location.pathname}#/login?token=${token}`;

/** The token in what somebody pasted: a login link or the token alone. */
export const loginToken = (text: string) =>
	/(?:^|[?&]token=)([0-9a-f]{32})$/.exec(text.trim())?.[1];
