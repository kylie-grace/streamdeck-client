# Verification

Initial implementation. Source review, successful compilation and physical
operation are distinct. Do not infer Mac/Elgato compatibility from bridge tests.
The parent project records actual builds, hashes, device observations and pending
tests in its STATUS and evidence directory.

Host baseline: upstream DeckBridge502c1fb passes46 focused Node-adapter tests
(virtual driver8, pure deck17, pure client21). This verifies host logic, not this
firmware or real CORA/macOS behavior.

Version 0.1.1 brightness and initial setup persistence are implemented, with
MCU compilation and physical qualification pending for this revision. Source
review checked the pinned Arduino 3.3.9 LEDC and Wi-Fi persistence APIs. The
existing portable codec tests do not exercise PWM hardware or SDK NVS writes.

For qualification, send welcome brightness 0, 50 and 100, plus a welcome without
the field (defaults to 100), then change `brightness.level` while connected.
Negative, over-100, fractional, string, boolean and null levels must produce a
visible protocol error; an update without a level is also invalid. Confirm
setup/disconnect/error screens restore full brightness and returning to the
grid reapplies its requested value. Compare the shared SDK and original FM1
settings before and after first-boot AP setup: `WiFi.persistent(false)` now runs
before any radio mode initialization; application configuration remains in
`vdeck`. These checks have not yet been performed on this revision.

Required native checks:

1. Build/image validation, RAM/flash size, safe dynamic install and original FM1
   namespace preservation. Return to Launcher and relaunch both applications.
2. Hardware display/touch edges, actual PSRAM allocations, six/fifteen-key mapping,
   aspect-preserving icons and visible target/setup/Launcher controls.
3. Pair with bridge via short code, store independent targets, reconnect with no
   stale icon/held state, revoke token and handle protocol upgrades visibly.
4. Real official Elgato pairing/actions, press/hold/release, dynamic images,
   page/profile changes and model switching on both Apple Silicon Macs.
5. Stress JPEG/BMP limits, malformed/oversized/truncated images, fragmentation,
   latest-image replacement, cumulative ACKs and image-update rate.
6. Wi-Fi loss/recovery, bridge restart, unreachable host, failed pairing, setup
   recovery, target switching and no action replay after reconnect.

Real FM1 USB/MIDI regression requires the owner to replace the PC USB connection
with the pedal. Full original/platform restoration is explicitly deferred,
not passed. These limits remain visible in the umbrella project.

## Installed device checkpoint

Version0.1.2 candidate adds normal-LAN Setup using the displayed IP and a
screen-key login (user `deck`). The same key protects initial AP setup. It keeps
the schema/target tokens unchanged and starts a recovery AP after15s of failed
LAN reconfiguration. Build, guarded app-only update and boot/status/return are
tracked in the parent STATUS; actual connected-LAN access/fallback and both-Mac
pairing are separate checks. A host test of the real authorization guard does
not establish radio/browser behavior.

Native v0.1.1 source65006ca is installed in the existing 0x3C0000/0x140000
slot. Its 1,272,464-byte raw app SHA-256 is
`3f4e2fab8257f4487c7bf14fa66be1e12dea6cfca0d28e445b4cf051d76732a1`.
Independent ROM checks matched it alongside Launcher, FM1 Buddy v2 and
Outrigger, with the table unchanged. The vdeck namespace record matched its
earlier snapshot with zero CRC errors after the other applications' installation.

The owner observed the setup screen. Firmware boot/status and the UART-requested
timer return to Launcher passed. Physical footer touch, brightness, configured
Wi-Fi, live Elgato images/actions and both Mac targets remain owner qualification.
The current raw image/checksum/readme is hash-verified in the SD firmware library.
