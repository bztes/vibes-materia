import { getRequestEvent } from '$app/server';
import { ORIGIN } from '$app/env/private';

/**
 * The app's URL. From ORIGIN (required in production), never from the Host header, so sign-in
 * links can't be pointed elsewhere. `pnpm dev` without ORIGIN falls back to the request.
 */
export const appOrigin = () => ORIGIN ?? getRequestEvent().url.origin;
