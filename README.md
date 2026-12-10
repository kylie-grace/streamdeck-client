![AppDeck component branding](docs/freenove/assets/streamdeck-client.svg)

AppDeck component branding illustration, not a screenshot.

# Native Stream Deck client — Freenove FNK0104S edition

This maintained source edition supports the Freenove touchscreen platform.
Read [changes, build instructions and qualification](FREENOVE_PLATFORM.md) for this component's integration, tested version and limitations.

**Recorded status:** Installed v0.1.7; Work Mac pairing/grid display reported; detailed actions/holds/profile/outage and Intel cases pending

## What this edition adds

- Render Mini/MK.2 button images natively and send touch down/up events to official Elgato actions.
- Save two computer targets, with protected Wi-Fi setup and one active normal-LAN connection.
- Keep the full-screen deck, Menu overlay, unavailable-state handling and checked Launcher return.

[Support for this fork](SUPPORT_FREENOVE.md) · [Contributing to this edition](CONTRIBUTING_FREENOVE.md)

**Engineering assisted by [Codex](https://github.com/codex) under the owner's direction.** [Credits and original authorship](CREDITS_FREENOVE.md).

[Maintained repository](https://github.com/kylie-grace/streamdeck-client) · [Platform handbook](https://github.com/kylie-grace/freenove-app-deck)

**Origin:** Independent source component of the Freenove platform; third-party authorship and notices remain credited separately.

**Source license:** `MIT`. Dependencies and assets retain their separate terms.

Media notices: [AppDeck-Artwork-LICENSE.txt](docs/freenove/assets/licenses/AppDeck-Artwork-LICENSE.txt).

---

## Preserved README

# Native Stream Deck for Freenove FNK0104S

A native ESP32-S3 touchscreen client for [DeckBridge](https://github.com/lukasMega/DeckBridge).
The official Elgato application on a Mac supplies actions, profiles and button
images. This client displays those images and sends down/up events; it does not
implement its own macro engine or embed a browser.

The project belongs to [esp32-platform](https://gitea.katrax.xyz/katrax/esp32-platform).
Work Mac connection/Elgato pairing and the enlarged deck/Menu are observed on
hardware. Actions, holds, profile changes and the personal Intel Mac still need
qualification; consult the umbrella STATUS for exact installed versions/results.

Version0.1.6 adds the estimated battery gauge beside Menu without reducing the
grid. It uses Launcher's **Settings → Battery installed** choice read-only,
the same GPIO9 voltage estimate (`~%`), and the requested USB/rising-voltage
charging hint. It does not recalibrate capacity or measure charge current.
The borrowed MIT helper/notice is in `third_party/launcher-battery`.

Version 0.1.2 offers the setup page on normal LAN Wi-Fi when connected, protected
by the setup key displayed on screen. A temporary hotspot remains the initial
Wi-Fi/recovery route; it is not needed for ordinary target reconfiguration on
the LAN. Both target tokens and saved Wi-Fi use the unchanged vdeck schema.

Version 0.1.1 applies DeckBridge's 0–100% brightness to the connected grid;
setup, connection and error screens use full brightness. It selects RAM Wi-Fi
configuration before the first setup hotspot or station initialization. This
release's brightness behavior still requires physical qualification.

- Mini: three columns, two rows. MK.2: five columns, three rows.
- Select the virtual model in DeckBridge's Browser deck settings. The screen
  follows the server's layout and reconnects on a supported model restart.
- **Menu → Switch Mac** switches saved Work Mac/Personal Mac connections.
- **Menu → Setup** opens configuration from a connected deck. Status/setup
  screens retain large footer controls. On first boot join the screen's
  `Deck Setup` Wi-Fi using the key displayed on the screen, then open
  `http://192.168.4.1`. Sign in with user **deck** and the displayed setup key
  (also the hotspot password). Enter your LAN Wi-Fi and each bridge's
  IPv4/port/pairing code. Blank password/code fields retain saved values.
- Once Wi-Fi is connected, **Setup** displays the normal LAN URL. Open it from
  either Mac/phone on that network using the same user/key; no hotspot is started
  for this path. If a LAN Wi-Fi change fails, the setup hotspot returns after15s.
- After saving, wait for the page's automatic pairing result, then tap **Done**
  to close setup and connect. Pairing with DeckBridge
  and pairing the virtual dock with the official Elgato application are distinct.
- **Menu → Launcher** releases held keys and returns through the existing bootloader's
  deep-sleep entry. Launcher must be in APP_TEST at0x10000 with DDLB=false;
  bootToApp=false keeps its menu open. No custom bootloader is installed here.

Build and install the **raw firmware.bin** as a separate Launcher application.
Never program this repository's standalone partition table/factory image over
the working platform. No independent self-updater is included.

[Build](docs/BUILD.md) · [hardware/UI](docs/HARDWARE_UI.md) ·
[dependencies](docs/DEPENDENCIES.md) · [testing](docs/TESTING.md).
