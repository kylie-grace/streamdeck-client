# Native Stream Deck for Freenove FNK0104S

A native ESP32-S3 touchscreen client for [DeckBridge](https://github.com/lukasMega/DeckBridge).
The official Elgato application on a Mac supplies actions, profiles and button
images. This client displays those images and sends down/up events; it does not
implement its own macro engine or embed a browser.

The project belongs to [esp32-platform](https://gitea.katrax.xyz/katrax/esp32-platform).
Current code is an initial implementation under development. Compilation,
physical display/input, Wi-Fi, bridge compatibility and actual Elgato pairing
are separate checks; consult the umbrella STATUS for observed results.

Version 0.1.1 applies DeckBridge's 0–100% brightness to the connected grid;
setup, connection and error screens use full brightness. It selects RAM Wi-Fi
configuration before the first setup hotspot or station initialization. This
release's brightness behavior still requires physical qualification.

- Mini: three columns, two rows. MK.2: five columns, three rows.
- Select the virtual model in DeckBridge's Browser deck settings. The screen
  follows the server's layout and reconnects on a supported model restart.
- **Target** switches between saved Work Mac and Personal Mac connections.
- **Setup** opens a local configuration page. On first boot join the screen's
  `Deck Setup` Wi-Fi using the key displayed on the screen, then open
  `http://192.168.4.1`. Enter your LAN Wi-Fi and each bridge's IPv4/port/pairing
  code. Blank password/code fields retain existing saved values.
- After saving, tap Setup to close setup and connect. Pairing with DeckBridge
  and pairing the virtual dock with the official Elgato application are distinct.
- **Launcher** releases held keys and returns through the existing bootloader's
  deep-sleep entry. Launcher must be in APP_TEST at0x10000 with DDLB=false;
  bootToApp=false keeps its menu open. No custom bootloader is installed here.

Build and install the **raw firmware.bin** as a separate Launcher application.
Never program this repository's standalone partition table/factory image over
the working platform. No independent self-updater is included.

[Build](docs/BUILD.md) · [hardware/UI](docs/HARDWARE_UI.md) ·
[dependencies](docs/DEPENDENCIES.md) · [testing](docs/TESTING.md).
