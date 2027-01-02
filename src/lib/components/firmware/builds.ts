import { buildState, listBuilds } from '#lib/remote/builds.remote.ts';
import { OPEN_BUILD_STATES, type BuildStatus } from '#lib/types.ts';
import { PolledQuery } from '#lib/ui/index.ts';

/** Badge tone of each status. */
export const buildTone = {
	queued: 'info',
	running: 'info',
	success: 'ok',
	failed: 'err',
	cancelled: 'neutral'
} as const satisfies Record<BuildStatus, string>;

export const isOpen = (b: { status: BuildStatus }) => OPEN_BUILD_STATES.includes(b.status);

/** The builds of a firmware, followed while one of them is open. */
export const followBuilds = (firmwareId: () => string) =>
	new PolledQuery(
		() => listBuilds(firmwareId()),
		(builds) => (builds.some(isOpen) ? 2000 : undefined)
	);

/**
 * A build with its log, followed until it is finished. For finished builds too: the browser may
 * still have the query's result from when the build was running.
 */
export const followBuild = (id: () => string | undefined) =>
	new PolledQuery(
		() => {
			const build = id();
			return build ? buildState(build) : undefined;
		},
		(build) => (build && isOpen(build) ? 1000 : undefined)
	);
