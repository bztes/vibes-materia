<!-- The device can't be reached (rebooting, Wi-Fi): tries again until it can. -->
<script lang="ts">
	import { refreshAll } from '$app/navigation';
	import { Notice } from '#sdk/device-ui';

	$effect(() => {
		let timer: ReturnType<typeof setTimeout>;
		const again = () => (timer = setTimeout(() => void refreshAll().finally(again), 3000));
		again();
		return () => clearTimeout(timer);
	});
</script>

<div class="mx-auto mt-12 max-w-xs">
	<Notice tone="warn">Can’t reach the device – trying again…</Notice>
</div>
