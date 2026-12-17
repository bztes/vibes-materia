import type { Capability, CapabilityDef } from '../types';

/**
 * The capabilities of this hub (`admin` and those its features declare), in the order to show:
 * the features', then `admin`. Filled by `registerCapabilities` before the shell mounts.
 */
export const CAPABILITIES: Capability[] = [];

/** Label and description of each capability in `CAPABILITIES`. */
export const CAPABILITY_INFO: Record<Capability, { label: string; description: string }> = {};

/** The capabilities this hub's build has (the generated entry, previews). */
export function registerCapabilities(defs: readonly CapabilityDef[]) {
	CAPABILITIES.length = 0;
	for (const key of Object.keys(CAPABILITY_INFO)) delete CAPABILITY_INFO[key];
	for (const { name, label, description } of [
		...defs.filter((d) => d.name !== 'admin'),
		...defs.filter((d) => d.name === 'admin')
	]) {
		CAPABILITIES.push(name);
		CAPABILITY_INFO[name] = { label, description };
	}
}

/** With `admin`: every capability. */
export const withAdmin = (caps: readonly Capability[]): Capability[] =>
	caps.includes('admin') ? [...CAPABILITIES] : [...caps];

/** For showing: `Admin`, else their names (`Devices, Scenes`), or ``. */
export function roleName(caps: readonly Capability[]): string {
	if (caps.includes('admin')) return 'Admin';
	return CAPABILITIES.filter((c) => caps.includes(c))
		.map((c) => CAPABILITY_INFO[c].label)
		.join(', ');
}
