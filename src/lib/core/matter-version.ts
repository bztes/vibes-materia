/**
 * Pinned: 1.6 changed the controller and lock APIs the firmware uses. To the package revision, as
 * those change the build too: 1.5.1~1 is the first to read the dynamic server's Kconfig option.
 */
export const ESP_MATTER_VERSION = '1.5.1~1';

/**
 * connectedhomeip commit of that esp-matter version (its `connectedhomeip/connectedhomeip`
 * submodule), source of `#sdk/matter-model`. Bump both together, then `pnpm gen:matter`.
 */
export const CHIP_COMMIT = 'b87051a95fc110c0cfbac278f232df55c89866de';
