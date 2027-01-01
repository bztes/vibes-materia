import { defineFeature } from '#sdk';

/** Where the history is read from. Each source has a query in the firmware and a parser in `ui/sources.ts`. */
const SOURCES = [{ value: 'clickhouse', label: 'ClickHouse' }];

export default defineFeature({
	type: 'feature',
	id: 'history',
	name: 'History',
	description:
		'Charts of past values – days, weeks, years – of this device and its paired devices: all values of a device at once, opened from its dialog; a value on a card opens its chart in a popup. Read from the database the OpenTelemetry collector writes to.',
	icon: 'chart-line',
	kinds: ['hub', 'device'],
	needs: ['ip'],
	wants: ['otel'],
	fields: [
		{
			type: 'select',
			key: 'source',
			label: 'Database',
			help: 'Where the collector stores the metrics.',
			default: 'clickhouse',
			options: SOURCES
		},
		{
			type: 'text',
			key: 'url',
			label: 'ClickHouse URL',
			help: 'HTTP interface of ClickHouse, usually port 8123.',
			default: '',
			required: true,
			placeholder: 'http://clickhouse.local:8123',
			pattern: { regex: /^https?:\/\/[^\s]+$/, message: 'ClickHouse URL: an http(s):// URL.' },
			perDevice: true
		},
		{
			type: 'text',
			key: 'user',
			label: 'User',
			help: 'Best a user that may only read the metrics table.',
			default: '',
			placeholder: 'default',
			maxLength: 64,
			perDevice: true
		},
		{
			type: 'text',
			key: 'password',
			label: 'Password',
			default: '',
			secret: true,
			maxLength: 128,
			perDevice: true
		},
		{
			type: 'text',
			key: 'table',
			label: 'Table',
			help: 'Metrics table name of the collector’s ClickHouse exporter, without _gauge or _sum.',
			default: 'telemetry.otel_metrics',
			required: true,
			pattern: {
				regex: /^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)?$/,
				message: 'Table: `database.table` or `table`, letters, digits and _ only.'
			},
			advanced: true,
			perDevice: true
		}
	],
	contribute({ settings, cfg }, out) {
		out
			.firmware()
			.source('espm_history.cpp', 'espm_history.h')
			.include('"espm_history.h"')
			.define({
				ESPM_HISTORY_SOURCE: String(settings.source),
				ESPM_HISTORY_CLICKHOUSE: settings.source === 'clickhouse',
				ESPM_HISTORY_URL: cfg('url'),
				ESPM_HISTORY_USER: cfg('user'),
				ESPM_HISTORY_PASSWORD: cfg('password'),
				ESPM_HISTORY_TABLE: cfg('table')
			})
			.sdkconfig({ CONFIG_MBEDTLS_CERTIFICATE_BUNDLE: true })
			.init('started', 'espm_history_init();');
		out.api(
			{
				method: 'GET',
				path: '/api/v1/history/series',
				summary: 'Series with a history',
				description:
					'This device’s (`admin` capability) and the paired devices’ the caller may read, with their current value.',
				auth: 'token',
				response: {
					source: 'clickhouse',
					devices: [
						{
							id: 'a1b2c3d4/node-17',
							name: 'Kitchen sensor',
							own: false,
							series: [
								{
									metric: 'temperature',
									labels: 'endpoint=1',
									unit: 'Cel',
									value: 21.4,
									kind: 'gauge'
								}
							]
						}
					]
				}
			},
			{
				method: 'GET',
				path: '/api/v1/history',
				summary: 'Past values of a device',
				description:
					'Every series of the device the caller may read (or the one given), in one query: at most 400 buckets (min. 1 minute) of avg/min/max/last each; each row starts with the series’ `metric|labels`. Diagnostics (`device.*`) only with `diagnostics=1`, then only them. The database’s answer is passed through unchanged: its format depends on `source`.',
				auth: 'token',
				params: [
					{ name: 'device', type: 'string', description: 'Device id', required: true, in: 'query' },
					{
						name: 'from',
						type: 'number',
						description: 'Unix seconds',
						required: true,
						in: 'query'
					},
					{ name: 'to', type: 'number', description: 'Unix seconds', required: true, in: 'query' },
					{
						name: 'points',
						type: 'number',
						description: 'At most this many buckets (20–400)',
						in: 'query'
					},
					{ name: 'metric', type: 'string', description: 'Only this series', in: 'query' },
					{
						name: 'labels',
						type: 'string',
						description: 'Its labels, e.g. `endpoint=1`',
						in: 'query'
					},
					{ name: 'diagnostics', type: 'string', description: '`1`: the diagnostics', in: 'query' }
				],
				response: { data: [['temperature|endpoint=1', 1763020800, 21.2, 20.9, 21.6, 21.4]] }
			}
		);
		out.valueTarget({ file: 'value-target.ts' });
		// A page of its own, not listed: a device's dialog links to it.
		out.page({
			id: 'history',
			title: 'History',
			icon: 'chart-line',
			path: '/history',
			order: 4,
			hidden: true
		});
		out.ui({
			page: 'history',
			file: 'HistoryPage.svelte',
			title: 'History',
			wide: true,
			plain: true,
			paths: ['[...device]'],
			order: 1,
			access: 'account'
		});
		out.spot({ spot: 'device-actions', file: 'DeviceHistoryLink.svelte' });
	}
});
