<!--
  One action of an automation: a device command or a scene, picked from one list (Picker: the
  devices by their group, the scenes last); for a device then its command and value.
-->
<script lang="ts">
	import Dial from './Dial.svelte';
	import Picker from './Picker.svelte';
	import { deviceGroups } from '../automations';
	import type { Lists } from './describe';
	import type { Draft, Resolved } from './drafts';
	import { choice, panel, side, withUnit } from './styles';

	let {
		draft = $bindable(),
		resolved,
		lists
	}: {
		draft: Draft;
		resolved: Resolved;
		lists: Lists;
	} = $props();

	/** A scene's value in the list; a device's is its key. */
	const SCENE = 'scene:';
	const groups = $derived([
		...deviceGroups(lists.targets),
		...(lists.scenes.length
			? [
					{
						label: 'Scenes',
						options: lists.scenes.map((sc) => ({
							value: SCENE + sc.id,
							label: sc.name,
							description: `${sc.members.length} device${sc.members.length === 1 ? '' : 's'}${sc.mine ? '' : ` · ${sc.owner}`}`
						}))
					}
				]
			: [])
	]);
	const label = $derived(
		!lists.scenes.length ? 'Device' : !lists.targets.length ? 'Scene' : 'Device or scene'
	);
	const picked = $derived(
		draft.type === 'scene' ? (draft.scene ? SCENE + draft.scene : '') : draft.target
	);

	function pick(v: string) {
		if (v === picked) return;
		draft.saved = undefined;
		if (v.startsWith(SCENE)) {
			draft.type = 'scene';
			draft.scene = v.slice(SCENE.length);
		} else {
			draft.type = 'endpoint';
			draft.target = v;
			draft.pickedArg = undefined;
		}
	}

	function pickCommand(id: string) {
		draft.saved = undefined;
		draft.picked = id;
		draft.pickedArg = undefined;
	}
	function pickArg(v: number) {
		draft.saved = undefined;
		draft.pickedArg = v;
	}

	const { ep, available, command, param, arg } = $derived(resolved);
</script>

<div class="grid gap-4">
	<Picker {groups} value={picked} {label} onpick={pick} />
	{#if draft.type === 'endpoint' && ep}
		<div class={panel}>
			{#if param && arg !== undefined && !param.options}
				<Dial
					bind:value={() => arg, pickArg}
					min={param.min}
					max={param.max}
					step={param.step ?? 1}
					label={param.label}
					format={withUnit(param.unit)}
				/>
			{/if}
			<div class={side}>
				<div class="grid grid-cols-2 gap-1" role="group" aria-label="Command">
					{#each available as c (c.id)}
						<button
							type="button"
							class={choice(command === c.id)}
							aria-pressed={command === c.id}
							title={c.label}
							onclick={() => pickCommand(c.id)}
						>
							{c.label}
						</button>
					{/each}
				</div>
				{#if param?.options && arg !== undefined}
					<span class="text-xs font-medium text-muted">{param.label}</span>
					<div class="grid grid-cols-3 gap-1" role="group" aria-label={param.label}>
						{#each param.options as o (o.value)}
							<button
								type="button"
								class={choice(arg === o.value)}
								aria-pressed={arg === o.value}
								onclick={() => pickArg(o.value)}
							>
								{o.label}
							</button>
						{/each}
					</div>
				{/if}
			</div>
		</div>
	{/if}
</div>
