<!-- A login link to pass on: as a QR code for a phone, and to copy. -->
<script lang="ts">
	import encodeQR from 'qr';
	import CopyField from './CopyField.svelte';
	import { loginUrl, type LoginToken } from './login-link';

	let { link }: { link: LoginToken } = $props();

	const url = $derived(loginUrl(link.token));
	const qr = $derived(`data:image/svg+xml,${encodeURIComponent(encodeQR(url, 'svg'))}`);
	const lasts = $derived(
		link.expiresIn >= 7200
			? `${Math.round(link.expiresIn / 3600)} hours`
			: `${Math.round(link.expiresIn / 60)} minutes`
	);
</script>

<div class="grid gap-3">
	<!-- White in dark mode too: scanners want dark on light. -->
	<img
		src={qr}
		alt="QR code of the login link"
		class="size-48 justify-self-center rounded-lg bg-white p-2"
	/>
	<CopyField value={url} label="Login link" />
	<p class="m-0 text-xs text-muted">
		Works once, within {lasts} and until the hub restarts. Whoever opens it is logged in.
	</p>
</div>
