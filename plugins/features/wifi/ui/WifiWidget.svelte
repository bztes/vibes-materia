<!-- Wi-Fi status. The network itself is a device setting (Settings tab). -->
<script lang="ts">
	import { Badge, Poll, Row } from '#sdk/device-ui';

	interface Status {
		connected: boolean;
		ssid?: string;
		rssi?: number;
		channel?: number;
		ip: string;
		mac: string;
	}

	const status = new Poll<Status>('/api/v1/wifi', 5000);
</script>

{#if status.current}
	{const s = $derived(status.current)}
	<Row label="Network">
		{#if s.connected}{s.ssid} <Badge tone="ok">{s.rssi} dBm</Badge>{:else}<Badge tone="err">
				offline
			</Badge>{/if}
	</Row>
	<Row label="IP address"><span class="font-mono">{s.ip || '–'}</span></Row>
	<Row label="MAC"><span class="font-mono">{s.mac}</span></Row>
{/if}
