// A value on a card with a history opens its chart in a popup.
import type { ValueTarget } from '#sdk/device-ui';
import { catalog, catalogDevice, loadCatalog } from './catalog.svelte';
import { seriesKey } from './sources';
import { valuePopup } from './value-popup';

const target: ValueTarget = (ref) => {
	// Loaded once on first use; the history page keeps it fresh.
	if (catalog.current === undefined && !catalog.error) void loadCatalog();
	const device = catalogDevice(ref);
	const value = seriesKey({ metric: ref.metric, labels: ref.labels ?? '' });
	if (!device?.series.some((s) => seriesKey(s) === value)) return;
	return {
		title: `History of ${ref.label}`,
		popup: valuePopup(device.name, ref.label, { device: device.id, value, pageLink: true })
	};
};

export default target;
