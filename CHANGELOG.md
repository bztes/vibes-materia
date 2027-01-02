# vibes-espmatter

## 0.19.5

### Patch Changes

- [`70a5b8d`](https://github.com/bztes/vibes-materia/commit/70a5b8daa87dc6cded5c8590c4b6b6c5a74bba82) Thanks [@bztes](https://github.com/bztes)! - The Hoymiles inverter peripheral connects to HM and HERF inverters, and tells when its radio module doesn't send.

## 0.19.4

### Patch Changes

- [`9f21c22`](https://github.com/bztes/vibes-materia/commit/9f21c22eb59ec91ec00eab46165d18c3bc8d5f35) Thanks [@bztes](https://github.com/bztes)! - Switching to a board with another chip works without updating the runner

## 0.19.3

### Patch Changes

- [`68e4471`](https://github.com/bztes/vibes-materia/commit/68e4471b4621f25501e5cea1f9f0d84960ace6a9) Thanks [@bztes](https://github.com/bztes)! - The app no longer freezes while building or after opening several devices

- [`d365109`](https://github.com/bztes/vibes-materia/commit/d36510957bde5203e767eb2295e741016a90d1e0) Thanks [@bztes](https://github.com/bztes)! - Builds use the new board after switching to one with another chip

## 0.19.2

### Patch Changes

- [`87fb9e9`](https://github.com/bztes/vibes-materia/commit/87fb9e9791a5e9ed2e796baf2d477b3dac781244) Thanks [@bztes](https://github.com/bztes)! - Allowing development devices such as Tasmota is now a switch in the hub's settings

## 0.19.1

### Patch Changes

- [`04e6dbc`](https://github.com/bztes/vibes-materia/commit/04e6dbcab1701f7ae90960b8bf6900c80d4d4652) Thanks [@bztes](https://github.com/bztes)! - Fix pairing of devices already on the network, and add an option to allow development devices such as Tasmota

## 0.19.0

### Minor Changes

- [`d5c2dab`](https://github.com/bztes/vibes-materia/commit/d5c2dab336e56a57693c86472f530d3ca5e18af8) Thanks [@bztes](https://github.com/bztes)! - The device web interface can be installed as an app

### Patch Changes

- [`d5c2dab`](https://github.com/bztes/vibes-materia/commit/d5c2dab336e56a57693c86472f530d3ca5e18af8) Thanks [@bztes](https://github.com/bztes)! - The device web interface is a SvelteKit app

## 0.18.0

### Minor Changes

- [`da4229c`](https://github.com/bztes/vibes-materia/commit/da4229cd720cd77adb94d2c1eb9876858b6a76fc) Thanks [@bztes](https://github.com/bztes)! - Sockets of a power strip and channels of a relay have their own dashboard cards, names and tags

### Patch Changes

- [`72958ca`](https://github.com/bztes/vibes-materia/commit/72958ca9e3ac9a9156f7bda207c60e5a84887c1f) Thanks [@bztes](https://github.com/bztes)! - Editing an automation or scene only changes what you edit

- [`1c067be`](https://github.com/bztes/vibes-materia/commit/1c067be80dcfe50fa1dc5d579d436caba6697945) Thanks [@bztes](https://github.com/bztes)! - Dashboard tiles show name and status next to the icon

- [`045e097`](https://github.com/bztes/vibes-materia/commit/045e09738353ed191713345e3e66cdf22a2c4629) Thanks [@bztes](https://github.com/bztes)! - More consistent cards, titles and settings rows, and fixes for cut-off cards on phones

## 0.17.0

### Minor Changes

- [`2600923`](https://github.com/bztes/vibes-materia/commit/2600923ae81b71611549ca8a0d0f7bfe11bd71a9) Thanks [@bztes](https://github.com/bztes)! - API tokens for hub accounts

- [`10da191`](https://github.com/bztes/vibes-materia/commit/10da1919729a23d818188a213a40a2c42e93e441) Thanks [@bztes](https://github.com/bztes)! - Hoymiles inverter peripheral

- [`2600923`](https://github.com/bztes/vibes-materia/commit/2600923ae81b71611549ca8a0d0f7bfe11bd71a9) Thanks [@bztes](https://github.com/bztes)! - Hub accounts log in with one-time links instead of passwords

- [`32ad945`](https://github.com/bztes/vibes-materia/commit/32ad94545beb4d45fd4e942b0bc8677cf922b3e8) Thanks [@bztes](https://github.com/bztes)! - Smart meter peripheral

### Patch Changes

- [`4f6673f`](https://github.com/bztes/vibes-materia/commit/4f6673fb35397088bedf4a89ed27ecc9c867812f) Thanks [@bztes](https://github.com/bztes)! - The wiring diagram draws all boards with their ports up

- [`9277662`](https://github.com/bztes/vibes-materia/commit/9277662014e03fb18b0b0f773755f3b6c2e6010a) Thanks [@bztes](https://github.com/bztes)! - Dev UI page: the component list opens from a menu button, the preview fills the screen

- [`e50ab67`](https://github.com/bztes/vibes-materia/commit/e50ab675499d125e822e0e7542130555863104c8) Thanks [@bztes](https://github.com/bztes)! - Back closes the open dialog in the device web interface

- [`f5f5137`](https://github.com/bztes/vibes-materia/commit/f5f5137426776bc62c475551561e5d91658fae5c) Thanks [@bztes](https://github.com/bztes)! - Hub firmware builds again with the current esp-matter package

- [`3452935`](https://github.com/bztes/vibes-materia/commit/3452935ff32e0b25c47810949cc43e5eae07e336) Thanks [@bztes](https://github.com/bztes)! - Run on Node.js 26 and update dependencies.

- [`978eb35`](https://github.com/bztes/vibes-materia/commit/978eb35ab1e707bf023e13d5c1828a9c118d3f9c) Thanks [@bztes](https://github.com/bztes)! - Fix removing the mail server in the admin settings

- [`9e3e494`](https://github.com/bztes/vibes-materia/commit/9e3e494c42e608c28d7703ae38c30fa53d1c627e) Thanks [@bztes](https://github.com/bztes)! - Update @bztes/vibes-pwdless to 0.2.0: safer sign-in links, confirmation codes and page guard. A new email address has to be confirmed with a code sent to it.

## 0.16.4

### Patch Changes

- [`aad60f0`](https://github.com/bztes/vibes-materia/commit/aad60f048e3f477024c4490d9e5ef83463245080) Thanks [@bztes](https://github.com/bztes)! - Automations and scenes: edited one screen at a time from an overview, devices picked from a list

- [`bdf7865`](https://github.com/bztes/vibes-materia/commit/bdf78652a7c951f70a94c9cc4f08e997986e17aa) Thanks [@bztes](https://github.com/bztes)! - Automation lists drop their search field

- [`331bcd0`](https://github.com/bztes/vibes-materia/commit/331bcd0b1b7f31b63a581f9d42ac93fd6af35a9b) Thanks [@bztes](https://github.com/bztes)! - Automations: the week view opens from the Upcoming row, a shorter overview and lists

- [`1512861`](https://github.com/bztes/vibes-materia/commit/151286110460a3f3f3240e1ed004b9e2d214aa58) Thanks [@bztes](https://github.com/bztes)! - Pairing a device goes screen by screen: scan, connecting, name, tags, sharing

- [`1512861`](https://github.com/bztes/vibes-materia/commit/151286110460a3f3f3240e1ed004b9e2d214aa58) Thanks [@bztes](https://github.com/bztes)! - The QR scanner focuses its camera and reads small or blurry codes more reliably

- [`1512861`](https://github.com/bztes/vibes-materia/commit/151286110460a3f3f3240e1ed004b9e2d214aa58) Thanks [@bztes](https://github.com/bztes)! - A scanned Matter QR code starts pairing right away

## 0.16.3

### Patch Changes

- [`83c284d`](https://github.com/bztes/vibes-materia/commit/83c284df5e9088a0e4ec62afbdcc0a7cbcd35edf) Thanks [@bztes](https://github.com/bztes)! - Scanning a QR code in a device's own web interface works again

## 0.16.2

### Patch Changes

- [`ba48327`](https://github.com/bztes/vibes-materia/commit/ba483270b48ba18cd4214304621149d3fc818801) Thanks [@bztes](https://github.com/bztes)! - Add dialog groups its items into scenes, automations and devices

- [`47004e0`](https://github.com/bztes/vibes-materia/commit/47004e00e033c8ce63dbf2d4d975de82baf71d80) Thanks [@bztes](https://github.com/bztes)! - Device pages are tabs in the header, at the bottom on phones; admin is in the user menu, shown as an avatar

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - An automation's name and tags sit in a labeled card of their own

- [`fbfd40c`](https://github.com/bztes/vibes-materia/commit/fbfd40cb4786e51bacaffe2685a1761e173b13da) Thanks [@bztes](https://github.com/bztes)! - Automations open their dialog with a tap and run from its header

- [`260f09b`](https://github.com/bztes/vibes-materia/commit/260f09b6ed3bfdbd80fa19837feef0230dc7e8f3) Thanks [@bztes](https://github.com/bztes)! - Automations page shows kind tiles and upcoming runs instead of a submenu

- [`7675566`](https://github.com/bztes/vibes-materia/commit/76755666412bd1b4a712f3272218a05510d325d0) Thanks [@bztes](https://github.com/bztes)! - Button automations are grouped by the device that starts them

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - Clock and held-for dials of automations have no label or −/+ buttons under them

- [`65ff84a`](https://github.com/bztes/vibes-materia/commit/65ff84a7bafc21938182340074dc5a28430f4c08) Thanks [@bztes](https://github.com/bztes)! - Dashboard shows devices as status tiles that open their controls

- [`6a24440`](https://github.com/bztes/vibes-materia/commit/6a244404c55ef5fd9c3059ff6641a035f181f6aa) Thanks [@bztes](https://github.com/bztes)! - Header drops the logo badge and shows no page title on the dashboard

- [`bf48e67`](https://github.com/bztes/vibes-materia/commit/bf48e675bf83eb0047efedface18065c4270d32c) Thanks [@bztes](https://github.com/bztes)! - History opens from an icon in a device's dialog; no history overview page

- [`cc3e661`](https://github.com/bztes/vibes-materia/commit/cc3e66189c96b5c750d469cbe6433ba8e48f58a7) Thanks [@bztes](https://github.com/bztes)! - Pairing a device is step by step: pair, then name and tags, then sharing

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - The held-for dial of sensor automations reads "for 5 min", or "now"

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - Sensor automations drop the hint under the condition

- [`763f445`](https://github.com/bztes/vibes-materia/commit/763f4450f72ee2900ec0006550fae1467586f33a) Thanks [@bztes](https://github.com/bztes)! - Dashboard tile icon opens the controls when there is nothing to switch

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - Timed automations pick Repeat or Once from a button group

- [`dd0947d`](https://github.com/bztes/vibes-materia/commit/dd0947d16dc1e72158ddd807fe458634fb51cfa8) Thanks [@bztes](https://github.com/bztes)! - Upcoming automation runs show first as a sideways-scrolling row of tiles

- [`9d1bc8b`](https://github.com/bztes/vibes-materia/commit/9d1bc8b329420888c1227ecfbd7a04f883a4eaaa) Thanks [@bztes](https://github.com/bztes)! - View-only devices, scenes and automations show values instead of controls

- [`c7ec60e`](https://github.com/bztes/vibes-materia/commit/c7ec60e2e23116de7a3e83b8c07382342f1ef956) Thanks [@bztes](https://github.com/bztes)! - Weekday buttons of timed automations fit on phones

## 0.16.1

### Patch Changes

- [`f3c057b`](https://github.com/bztes/vibes-materia/commit/f3c057bfe1327b08e8ffb30acc7c333f1ed78d3f) Thanks [@bztes](https://github.com/bztes)! - Device web interface builds again for hubs with the Matter controller

## 0.16.0

### Minor Changes

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Hub accounts are edited on their own page instead of a dialog

- [`4e64255`](https://github.com/bztes/vibes-materia/commit/4e64255921a9df3dbd1dd7dce78f8360d71c8861) Thanks [@bztes](https://github.com/bztes)! - The "+" in the header adds scenes, automations and devices from every page

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Device web interface: account settings on their own page

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Device, scene and automation dialogs have tabs, sharing on its own, and GNOME-style header buttons

- [`5e53cda`](https://github.com/bztes/vibes-materia/commit/5e53cda3a6b55f21c7f2a5ceee5955af3ba99baa) Thanks [@bztes](https://github.com/bztes)! - Holding a device card on the dashboard opens its settings, like scenes

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Hub accounts and groups get capabilities; devices, scenes and automations have an owner and are shared with accounts, groups or everyone

- [`c8db7b9`](https://github.com/bztes/vibes-materia/commit/c8db7b9704db467df16a09220a70868fd5556ab2) Thanks [@bztes](https://github.com/bztes)! - Pairing a device can scan its QR code with the camera

### Patch Changes

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Deleting a scene, automation, device, account or group asks in a dialog

- [`099a54b`](https://github.com/bztes/vibes-materia/commit/099a54b861be8d353d30a3d76bc193e672b67dd3) Thanks [@bztes](https://github.com/bztes)! - Hub admins and device grants carry over to capabilities and shares

## 0.15.1

### Patch Changes

- [`d38414f`](https://github.com/bztes/vibes-materia/commit/d38414fc51c5f15149c45199386af1d6aee737c0) Thanks [@bztes](https://github.com/bztes)! - Sign-in, passkeys and "confirm it's you" run on @bztes/vibes-pwdless

## 0.15.0

### Minor Changes

- [`da4a6e4`](https://github.com/bztes/vibes-materia/commit/da4a6e4eab0b127264a3cb02b01f0b891d0322c1) Thanks [@bztes](https://github.com/bztes)! - ORIGIN is now required and works again; ADDRESS_HEADER and XFF_DEPTH are gone

- [`da4a6e4`](https://github.com/bztes/vibes-materia/commit/da4a6e4eab0b127264a3cb02b01f0b891d0322c1) Thanks [@bztes](https://github.com/bztes)! - Sign in with passkeys or an emailed sign-in link instead of passwords

- [`65c33b5`](https://github.com/bztes/vibes-materia/commit/65c33b55591fa56ff84f2830796d37f3a5913e56) Thanks [@bztes](https://github.com/bztes)! - Scenes have their own page

- [`1b417d6`](https://github.com/bztes/vibes-materia/commit/1b417d695afd7d922231b5d2cec5d2b7653844d3) Thanks [@bztes](https://github.com/bztes)! - Repeating and one-off automations share one Timed tab, with Upcoming as its other view

### Patch Changes

- [`3536e49`](https://github.com/bztes/vibes-materia/commit/3536e49917cb674fd0831ab3e4faa9001104d943) Thanks [@bztes](https://github.com/bztes)! - Automation group cards drop their count and add button, the kind text above them is gone

- [`7b3566d`](https://github.com/bztes/vibes-materia/commit/7b3566d89eef6502e7a445ef21f03edd8a517ace) Thanks [@bztes](https://github.com/bztes)! - Automations show a card per group and the upcoming week as its own card

- [`f98df86`](https://github.com/bztes/vibes-materia/commit/f98df8603434699e38dd4e8a7c60b2a687cc4af4) Thanks [@bztes](https://github.com/bztes)! - Automations add through a + in the page header, like the dashboard

- [`45aa85f`](https://github.com/bztes/vibes-materia/commit/45aa85fe3a64bd5fca6e9b919674c2c6b3fd3162) Thanks [@bztes](https://github.com/bztes)! - A device is removed from its edit dialog

- [`0607a8f`](https://github.com/bztes/vibes-materia/commit/0607a8f020158ae442a3dc2295b83a7de0bf359d) Thanks [@bztes](https://github.com/bztes)! - Device web interface pages and their subpages are in a sidebar, collapsed on mobile

- [`d943e8d`](https://github.com/bztes/vibes-materia/commit/d943e8deae8095d52ba601593f2492faa8e1d798) Thanks [@bztes](https://github.com/bztes)! - The device web interface's user menu is at the foot of the sidebar

- [`e5caf0d`](https://github.com/bztes/vibes-materia/commit/e5caf0d7ff8b330a5fd5712aadb8ec681dbc12f4) Thanks [@bztes](https://github.com/bztes)! - Dialogs fill the whole screen on mobile, the history chart in them its height

- [`d67a19b`](https://github.com/bztes/vibes-materia/commit/d67a19b784d898688463552076457cab94c809d0) Thanks [@bztes](https://github.com/bztes)! - History shows a tile per device; a tile opens its charts

- [`5b7d896`](https://github.com/bztes/vibes-materia/commit/5b7d896af97ed77e1a091b5a735a569d0ef9150a) Thanks [@bztes](https://github.com/bztes)! - New Materia logo.

- [`241333e`](https://github.com/bztes/vibes-materia/commit/241333e23d4ae4f4661165cf68dd28469e4cf34e) Thanks [@bztes](https://github.com/bztes)! - Scenes in the dashboard's tag groups, held to edit; a + in the page header makes a scene or pairs a device

## 0.14.0

### Minor Changes

- [`f1f5b53`](https://github.com/bztes/vibes-materia/commit/f1f5b5399ba0803af39d441926273353138c129c) Thanks [@bztes](https://github.com/bztes)! - Automations get an Upcoming tab and a tab per kind

### Patch Changes

- [`618761e`](https://github.com/bztes/vibes-materia/commit/618761e503059dedafb2710d69ac0c438f2276dc) Thanks [@bztes](https://github.com/bztes)! - Keep device web UI sessions when the device is briefly unreachable or others log in

- [`c40a18c`](https://github.com/bztes/vibes-materia/commit/c40a18c624b58f97232d403236b41c894383d38b) Thanks [@bztes](https://github.com/bztes)! - Page no longer scrolls behind an open dialog

## 0.13.0

### Minor Changes

- [`7d16ff6`](https://github.com/bztes/vibes-materia/commit/7d16ff6f84c7749325332dd390d799b30882674c) Thanks [@bztes](https://github.com/bztes)! - Heat pump reports running state and power draw

- [`6922582`](https://github.com/bztes/vibes-materia/commit/692258216a93ccb61a38d88bdbfa69f1f0ef09af) Thanks [@bztes](https://github.com/bztes)! - Heat pump calibrates its CN-TH feed on its own

- [`027821e`](https://github.com/bztes/vibes-materia/commit/027821e8d564199be1cd080b8d3b35bc82ba3a0f) Thanks [@bztes](https://github.com/bztes)! - Heat pump room temperature from a linked sensor

## 0.12.0

### Minor Changes

- [`827d219`](https://github.com/bztes/vibes-materia/commit/827d219dc3957ba3c1c0fbe6b0a0ac829edcdd7b) Thanks [@bztes](https://github.com/bztes)! - Admins can change the owner of automations and scenes

- [`827d219`](https://github.com/bztes/vibes-materia/commit/827d219dc3957ba3c1c0fbe6b0a0ac829edcdd7b) Thanks [@bztes](https://github.com/bztes)! - Tags for grouping automations

### Patch Changes

- [`0fb1f92`](https://github.com/bztes/vibes-materia/commit/0fb1f92f9eb4b9ba0f1293cd9cd090434210fd5e) Thanks [@bztes](https://github.com/bztes)! - Blurred dialog backdrops

## 0.11.0

### Minor Changes

- [`3238af8`](https://github.com/bztes/vibes-materia/commit/3238af8a96ff7ab5db10becab72431fe17986f30) Thanks [@bztes](https://github.com/bztes)! - Remove device subdomains

- [`698ada9`](https://github.com/bztes/vibes-materia/commit/698ada9ca8611c669e1e7349aac3aced2589ec87) Thanks [@bztes](https://github.com/bztes)! - Remove the firmware's Devices tab

### Patch Changes

- [`325d9b5`](https://github.com/bztes/vibes-materia/commit/325d9b54c4d76b922a2edde87881067f9246d91a) Thanks [@bztes](https://github.com/bztes)! - Wi-Fi access point stays off on devices that had it enabled

## 0.10.0

### Minor Changes

- [`4a78043`](https://github.com/bztes/vibes-materia/commit/4a7804339d48633ba3b5ae918380cf9c0581f7e4) Thanks [@bztes](https://github.com/bztes)! - Device settings in the web interface

- [`4a78043`](https://github.com/bztes/vibes-materia/commit/4a7804339d48633ba3b5ae918380cf9c0581f7e4) Thanks [@bztes](https://github.com/bztes)! - Wi-Fi network set in device settings

### Patch Changes

- [`c19e236`](https://github.com/bztes/vibes-materia/commit/c19e236f9f4fd1f565fd4ed0c5b6159b1adca6a6) Thanks [@bztes](https://github.com/bztes)! - No open Wi-Fi access point

## 0.9.0

### Minor Changes

- [`4a4c696`](https://github.com/bztes/vibes-materia/commit/4a4c696eb6dd02347578c69efdabf2c01e54d5bb) Thanks [@bztes](https://github.com/bztes)! - Rename to Materia

## 0.8.0

### Minor Changes

- [`147be2a`](https://github.com/bztes/vibes-espmatter/commit/147be2a7dd78a8e0fad7df29ee03c2e1de78d32d) Thanks [@bztes](https://github.com/bztes)! - A settings page for every user: change the password and export or import the setup (locations, firmwares, devices); admins can do the latter for any user.

### Patch Changes

- [`ca653a5`](https://github.com/bztes/vibes-espmatter/commit/ca653a59a7a66d7fffe99fe99ffc5077760b931c) Thanks [@bztes](https://github.com/bztes)! - Store the data in the `/data` volume in docker

- [`31ee672`](https://github.com/bztes/vibes-espmatter/commit/31ee6729e2a6f6163b295cbbbc77a2fd94313f79) Thanks [@bztes](https://github.com/bztes)! - Devices get their firmware updates over Matter from their hub – builds from the app for own devices, the makers' updates for all others; the hub's firmware carries the radio's.

## 0.7.0

### Minor Changes

- [`f56d063`](https://github.com/bztes/vibes-espmatter/commit/f56d06386a7db39eb33cdf44faafce831c3fbf55) Thanks [@bztes](https://github.com/bztes)! - Clicking a value on a device card opens its history; the chart icon is gone.

### Patch Changes

- [`1eb597b`](https://github.com/bztes/vibes-espmatter/commit/1eb597b46c51e6f31054b9e72102243661ba9406) Thanks [@bztes](https://github.com/bztes)! - The history page shows all values of a device at once; values on cards and charts open large in a popup.

- [`4620476`](https://github.com/bztes/vibes-espmatter/commit/4620476c1759c04c05821cf14e8b53d97dd51f41) Thanks [@bztes](https://github.com/bztes)! - The history API reads one value or all values of a device from one endpoint.

- [`2d43c01`](https://github.com/bztes/vibes-espmatter/commit/2d43c01c2494bd53fb38769de7235860469f8f62) Thanks [@bztes](https://github.com/bztes)! - Device web interface popups and title menus share one implementation.

## 0.6.0

### Minor Changes

- [`27f3d7f`](https://github.com/bztes/vibes-espmatter/commit/27f3d7f1eb81d9de9bf782731be6224791e83aac) Thanks [@bztes](https://github.com/bztes)! - Add a Docker health check

### Patch Changes

- [`aeb33e5`](https://github.com/bztes/vibes-espmatter/commit/aeb33e5bfd1401e46dd247580237e9ea90460d75) Thanks [@bztes](https://github.com/bztes)! - Automations show when they last ran.

- [`9e80364`](https://github.com/bztes/vibes-espmatter/commit/9e80364c8b749658a45e3caa57c1da21f4e5bc12) Thanks [@bztes](https://github.com/bztes)! - Device web interface header shows the page title, which opens the page list.

- [`b0c8102`](https://github.com/bztes/vibes-espmatter/commit/b0c8102b24fe12a80f0deafb387f8c9fa776f1b7) Thanks [@bztes](https://github.com/bztes)! - The chart icon on a device card opens the history page for that device.

- [`54606c6`](https://github.com/bztes/vibes-espmatter/commit/54606c6cd528b2236bffe605addb911fbd8e074c) Thanks [@bztes](https://github.com/bztes)! - The history page shows its header on the page and the stats with the chart in a card.

## 0.5.1

### Patch Changes

- [`e2a569e`](https://github.com/bztes/vibes-espmatter/commit/e2a569ecee8808b73472fbd2eaa97ebf88f10181) Thanks [@bztes](https://github.com/bztes)! - Buttons, fields, selects and segmented controls share the same heights.

- [`8bd0613`](https://github.com/bztes/vibes-espmatter/commit/8bd061339be1835d1381a6c6f682a0412dc86595) Thanks [@bztes](https://github.com/bztes)! - Fix the arm64 docker build running on the target platform.

- [`839e282`](https://github.com/bztes/vibes-espmatter/commit/839e28294b390ccbb16cdbd1781a270c092e077b) Thanks [@bztes](https://github.com/bztes)! - The history card's header shows the device, value and time range, with the controls as icons.

- [`02c3558`](https://github.com/bztes/vibes-espmatter/commit/02c35588d2f0b6ca91c35a21ffbb155498ee86b1) Thanks [@bztes](https://github.com/bztes)! - History remembers the picked value per device.

- [`8867199`](https://github.com/bztes/vibes-espmatter/commit/8867199914b78d80dc68ddc85318e96bbe040b0f) Thanks [@bztes](https://github.com/bztes)! - README setup uses the Docker image, development moved to CONTRIBUTING.

- [`4fb0a89`](https://github.com/bztes/vibes-espmatter/commit/4fb0a897566b79f4622d769fe7cd62cf6dac7e41) Thanks [@bztes](https://github.com/bztes)! - Docker image is published to GHCR.

- [`3c12abc`](https://github.com/bztes/vibes-espmatter/commit/3c12abcb8c96774289a8d2073fbe8e899bb0f20e) Thanks [@bztes](https://github.com/bztes)! - Scenes show as cards on the dashboard and are managed on the automations page.

## 0.5.0

### Minor Changes

- [`dedaa7d`](https://github.com/bztes/vibes-espmatter/commit/dedaa7d19e9f463ccfe5d927d7838fcd2f1c59fe) Thanks [@bztes](https://github.com/bztes)! - The hub exports paired devices’ battery to OpenTelemetry and history.

- [`090e45f`](https://github.com/bztes/vibes-espmatter/commit/090e45f018ed44c4b079cce53f2b7c48a5749774) Thanks [@bztes](https://github.com/bztes)! - Firmware builds can be deleted.

- [`2192204`](https://github.com/bztes/vibes-espmatter/commit/21922043475d0ad8a3b02a9c105f02baacb16366) Thanks [@bztes](https://github.com/bztes)! - Link devices to each other from the hub, so they talk directly.

- [`c13437c`](https://github.com/bztes/vibes-espmatter/commit/c13437c38fc0561c92f97900f8bd62c49a03d46a) Thanks [@bztes](https://github.com/bztes)! - The history chart takes presets like today, steps back and forth, custom ranges and zooming by dragging.

- [`d544351`](https://github.com/bztes/vibes-espmatter/commit/d5443513b009f95a5d0bcf21bc4d3d3ec75fa455) Thanks [@bztes](https://github.com/bztes)! - History shows fitting stats and charts for counters and states, and counters are exported as OpenTelemetry sums.

- [`c13437c`](https://github.com/bztes/vibes-espmatter/commit/c13437c38fc0561c92f97900f8bd62c49a03d46a) Thanks [@bztes](https://github.com/bztes)! - Widgets can show a popover next to an element, placed on the side with room.

### Patch Changes

- [`45f43cf`](https://github.com/bztes/vibes-espmatter/commit/45f43cfbe94e980d4c68a2cc9e7793499a922042) Thanks [@bztes](https://github.com/bztes)! - Publish the docker image for arm64 too and build it like the other vibes projects

## 0.4.0

### Minor Changes

- [`1a96229`](https://github.com/bztes/vibes-espmatter/commit/1a96229cced35b03ccc613ff1ba18da1cfbb6916) Thanks [@bztes](https://github.com/bztes)! - The app link of hubs and devices is part of every firmware, set in one place and shown as a diagram.

- [`77d9865`](https://github.com/bztes/vibes-espmatter/commit/77d98658e6ecd13f72de873e275a2707a0ee1236) Thanks [@bztes](https://github.com/bztes)! - Firmware settings list the boards last, only those that run the chosen features and peripherals.

- [`208d20b`](https://github.com/bztes/vibes-espmatter/commit/208d20b630f1c75776dac16e18a2a7e4a0d7570a) Thanks [@bztes](https://github.com/bztes)! - The settings stored on the board have their own Device settings tab; the rest is under General.

- [`f9aab9c`](https://github.com/bztes/vibes-espmatter/commit/f9aab9ca9ed58e1e09bcee96d78848f3f18a9a9a) Thanks [@bztes](https://github.com/bztes)! - Firmware settings and device settings are separate: per-device values are set only on each device.

- [`d167bf7`](https://github.com/bztes/vibes-espmatter/commit/d167bf7ada32e5eb365874ca5b55b8cb2591ec8f) Thanks [@bztes](https://github.com/bztes)! - Firmware and devices share one page: each firmware lists its devices.

- [`f85699f`](https://github.com/bztes/vibes-espmatter/commit/f85699f9bcb85c2c3a69ad6b93160b993a6240d9) Thanks [@bztes](https://github.com/bztes)! - The app reaches Thread devices through their hub, e.g. to start an update check right away.

- [`208d20b`](https://github.com/bztes/vibes-espmatter/commit/208d20b630f1c75776dac16e18a2a7e4a0d7570a) Thanks [@bztes](https://github.com/bztes)! - Device settings live on the board only and are read and written there, over the air or over USB in any mix.

### Patch Changes

- [`208d20b`](https://github.com/bztes/vibes-espmatter/commit/208d20b630f1c75776dac16e18a2a7e4a0d7570a) Thanks [@bztes](https://github.com/bztes)! - Device subdomains use the public URL and are entered as a subdomain.

## 0.3.0

### Minor Changes

- [`00291f1`](https://github.com/bztes/vibes-espmatter/commit/00291f1ebdc7132f2dcb830f97043aed26df5e3d) Thanks [@bztes](https://github.com/bztes)! - The project is rebuilt as ESPMatter Studio: firmwares are built once and set up per device, devices update over the air from the app.

- [`70904b6`](https://github.com/bztes/vibes-espmatter/commit/70904b62901e18487315725e997baa67d7fe46d7) Thanks [@bztes](https://github.com/bztes)! - New History feature: charts that show how values such as temperature changed over time, for the Matter hub and its connected devices.

- [`d839239`](https://github.com/bztes/vibes-espmatter/commit/d839239e45735aad2db51437bd350dc060457ad2) Thanks [@bztes](https://github.com/bztes)! - Firmware is built by runners that connect to the app with a token and may run on any machine, even behind NAT. The app no longer needs the Docker socket; existing runners must be added again.

- [`d968b0c`](https://github.com/bztes/vibes-espmatter/commit/d968b0c9a294619d3c11853473c3ab9a2fb996a3) Thanks [@bztes](https://github.com/bztes)! - Scenes can only be activated, and show as active while their devices are as the scene sets them. Deactivating ("back to before") is removed.

## 0.2.1

### Patch Changes

- [`d925baf`](https://github.com/bztes/vibes-espmatter/commit/d925baf38b9f7956284ec083ecbf0f93d781df38) Thanks [@bztes](https://github.com/bztes)! - The page menu of the device web interface is now ordered by path, so the dashboard comes before Setup.

- [`1346bab`](https://github.com/bztes/vibes-espmatter/commit/1346bab43f1be2b35a0fd8ff8074575c04ccb3d3) Thanks [@bztes](https://github.com/bztes)! - The device web interface no longer shows the page tabs in its header: the pages (Dashboard, Setup) are now in the user menu.

- [`086a314`](https://github.com/bztes/vibes-espmatter/commit/086a314df58658e02922b98c6b5e381ea66f1dac) Thanks [@bztes](https://github.com/bztes)! - Renaming a Matter device now drops spaces at the start and end of the new name.

- [`0eb68f8`](https://github.com/bztes/vibes-espmatter/commit/0eb68f811b351e9776849bd09a65ee6a47ce793a) Thanks [@bztes](https://github.com/bztes)! - Fix commissioning of Thread devices failing with `CHIP_ERROR_TIMEOUT` at `FindOperationalForStayActive` once a few Thread nodes are paired: the Thread border router now has room for 64 mDNS services (was 10), so every node's SRP registration is published.

## 0.2.0

### Minor Changes

- [`4e20be5`](https://github.com/bztes/vibes-espmatter/commit/4e20be52eb57f47f4d3a6e45140e8e98f2316d0e) Thanks [@bztes](https://github.com/bztes)! - The first account to sign up becomes the admin, who can now reopen sign-up for more accounts on the admin page.

- [`4e20be5`](https://github.com/bztes/vibes-espmatter/commit/4e20be52eb57f47f4d3a6e45140e8e98f2316d0e) Thanks [@bztes](https://github.com/bztes)! - Run ESP-IDF in its own `idf` compose service (the official `espressif/idf` image running `idf-worker.py`) instead of bundling it in the app image, which is now a small Node image. Build workers are set up by the admin on the new admin page (`/admin`) instead of with `IDF_PATH`, `IDF_PYTHON` and `MAX_WORKSPACES`: add several workers (`idf-worker.py` URLs or local ESP-IDF checkouts) to build in parallel. Builds can't be started until a worker is enabled. After upgrading, add the `idf` service there as a worker (`http://idf:3001`).

### Patch Changes

- [`4e20be5`](https://github.com/bztes/vibes-espmatter/commit/4e20be52eb57f47f4d3a6e45140e8e98f2316d0e) Thanks [@bztes](https://github.com/bztes)! - Move sign-out (and the admin page link) into an account menu in the header, and tell the user when "Run build" reuses the existing build because the configuration is already built.

## 0.1.1

### Patch Changes

- [`5fbd22d`](https://github.com/bztes/vibes-espmatter/commit/5fbd22d20012e4343d201252632f1e783f590c70) Thanks [@bztes](https://github.com/bztes)! - Fix the Docker image release running out of disk space on the GitHub runner.

## 0.1.0

### Minor Changes

- [`e9c8899`](https://github.com/bztes/vibes-espmatter/commit/e9c8899d9bcb2333a7a8381d570edb4523b77930) Thanks [@bztes](https://github.com/bztes)! - Set up versioned releases with changesets, and show the app version in the footer.
