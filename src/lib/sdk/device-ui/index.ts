/**
 * `#sdk/device-ui` – building blocks for widgets of the device web interface. Widgets are Svelte
 * components in a plugin's `ui/` folder; they get their `props` (from `contribute`) and talk to the
 * device with `api()` / `Poll`. Styling: these components, Tailwind with the tokens of `theme.css`.
 */
export { default as Button, button } from './Button.svelte';
export { default as Toggle } from './Toggle.svelte';
export { default as Stat } from './Stat.svelte';
export { default as Badge, badge } from './Badge.svelte';
export { default as Avatar } from './Avatar.svelte';
export { default as Row } from './Row.svelte';
export { default as Panel, panel } from './Panel.svelte';
export { default as Section } from './Section.svelte';
export { default as SectionCard } from './SectionCard.svelte';
export { default as SettingRow } from './SettingRow.svelte';
export { default as OptionCard, optionCard } from './OptionCard.svelte';
export { default as SectionTitle, sectionTitle } from './SectionTitle.svelte';
export { default as IconTile } from './IconTile.svelte';
export { default as ItemText } from './ItemText.svelte';
export { default as BackLink } from './BackLink.svelte';
export { default as Loading } from './Loading.svelte';
export { default as Slider } from './Slider.svelte';
export { default as Notice } from './Notice.svelte';
export { default as Segmented } from './Segmented.svelte';
export { default as Dialog } from './Dialog.svelte';
export { default as DialogTab } from './DialogTab.svelte';
export { default as ConfirmDialog } from './ConfirmDialog.svelte';
export type { DialogTabDef } from './dialog-tab.svelte';
export { default as Popover } from './Popover.svelte';
export { default as PopupHost } from './PopupHost.svelte';
export { openPopup, type Popup } from './popup.svelte';
export { default as TitleMenu } from './TitleMenu.svelte';
export { default as MenuItem } from './MenuItem.svelte';
export { default as Input, input } from './Input.svelte';
export { default as Select, select, type SelectGroup, type SelectOption } from './Select.svelte';
export { default as Checkbox } from './Checkbox.svelte';
export { default as Radio } from './Radio.svelte';
export { default as Spinner } from './Spinner.svelte';
export { default as Code, code } from './Code.svelte';
export { default as CodeBlock, codeBlock } from './CodeBlock.svelte';
export { default as Spot } from './Spot.svelte';
export {
	registerSpotItems,
	type SpotName,
	type Spots,
	type DeviceContext,
	type DeviceRef,
	type SpotItem
} from './spots.svelte';
export { default as ValueLink } from './ValueLink.svelte';
export {
	registerValueTargets,
	type ValueRef,
	type ValueSeries,
	type ValueTarget,
	type ValueLinkTarget
} from './values.svelte';
export {
	api,
	ApiError,
	errorText,
	formatBytes,
	formatDuration,
	formatNumber,
	getToken,
	setToken,
	onUnauthorized
} from './api';
export { Poll } from './poll.svelte';
export { Stored } from './stored.svelte';
export { default as ApiTokens } from './ApiTokens.svelte';
export { default as LoginLink } from './LoginLink.svelte';
export { loginToken, type LoginToken } from './login-link';
export { default as Card } from './Card.svelte';
export { cardHeader, provideCardHeader } from './card-header.svelte';
export { pageHeader, providePageHeader } from './page-header.svelte';
export { session, can } from './session.svelte';
export { CAPABILITIES, CAPABILITY_INFO, registerCapabilities, roleName, withAdmin } from './roles';
export { route } from './route.svelte';
export type { SpotStory, Story, ValueTargetStory } from './story';
