import { ctrl, defineBoard, gnd, gpio, named, nc, power } from '#sdk';

export default defineBoard({
	id: 'esp32-c6-devkitc-1',
	name: 'ESP32-C6-DevKitC-1',
	vendor: 'Espressif',
	chip: 'esp32c6',
	description: 'Official C6 dev board: Wi-Fi 6, BLE and Thread/Zigbee radio, two USB-C ports.',
	url: 'https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32c6/esp32-c6-devkitc-1/',
	flashMB: 8,
	psram: 'none',
	usb: 'both',
	led: { gpio: 8, type: 'ws2812' },
	button: { gpio: 9 },
	buses: { i2c: { sda: 6, scl: 7 }, uart: { tx: 5, rx: 4 } },
	headers: {
		left: [
			nc(),
			gnd(),
			gpio(12, ['USB D-']),
			gpio(13, ['USB D+']),
			gnd(),
			gpio(9, ['BOOT', 'strapping']),
			gpio(18),
			gpio(19),
			gpio(20),
			gpio(21),
			gpio(22),
			gpio(23),
			gpio(15, ['strapping']),
			named('RX', 17, ['U0RXD'], 'console'),
			named('TX', 16, ['U0TXD'], 'console'),
			gnd()
		],
		right: [
			nc(),
			gnd(),
			power('5V'),
			gpio(3),
			gpio(2),
			gpio(11),
			gpio(10),
			gpio(8, ['RGB LED', 'strapping']),
			gpio(1),
			gpio(0),
			gpio(7),
			gpio(6),
			gpio(5, ['strapping']),
			gpio(4, ['strapping']),
			ctrl('RST'),
			power('3V3')
		]
	}
});
