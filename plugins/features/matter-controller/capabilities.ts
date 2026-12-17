import type { CapabilityDef } from '#sdk';

/** Pair devices; full access to every device `n…`. */
export const DEVICES: CapabilityDef = {
	name: 'devices',
	label: 'Devices',
	description: 'Pair new devices; full access to every device – share, link, update, remove',
	resource: 'n'
};

/** Full access to every scene `s…` (with automations). */
export const SCENES: CapabilityDef = {
	name: 'scenes',
	label: 'Scenes',
	description: 'Full access to every scene – also others’',
	resource: 's'
};

/** Full access to every automation `r…` (with automations). */
export const AUTOMATIONS: CapabilityDef = {
	name: 'automations',
	label: 'Automations',
	description: 'Full access to every automation – also others’',
	resource: 'r'
};
