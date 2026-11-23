# Verification

Initial implementation. Source review, successful compilation and physical
operation are distinct. Do not infer Mac/Elgato compatibility from bridge tests.
The parent project records actual builds, hashes, device observations and pending
tests in its STATUS and evidence directory.

Host baseline: upstream DeckBridge502c1fb passes46 focused Node-adapter tests
(virtual driver8, pure deck17, pure client21). This verifies host logic, not this
firmware or real CORA/macOS behavior.

Version 0.1.1 brightness and initial setup persistence are implemented and
compiled, and retained in the installed v0.1.2 update. Physical brightness and
configured-Wi-Fi qualification remain pending. Source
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

Version0.1.2 adds normal-LAN Setup using the displayed IP and a
screen-key login (user `deck`). The same key protects initial AP setup. It keeps
the schema/target tokens unchanged and starts a recovery AP after15s of failed
LAN reconfiguration. Build, guarded app-only update and boot/status/return are
tracked in the parent STATUS; actual connected-LAN access/fallback and both-Mac
pairing are separate checks. A host test of the real authorization guard does
not establish radio/browser behavior.

Native v0.1.2 source42870cb is installed in the existing0x3C0000/0x140000
slot. Its1,281,008-byte raw app SHA-256 is
`35df69f843d16249786d9d7ce35dfa2156dd6b1f0166a11036be5c054e29bc75`.
Build `20261123-120721-streamdeckclient-e0c7f6d3` passed with29,712 bytes spare.
A guarded paired Launcher/Native ROM update independently verified both apps,
the byte-identical protected64 KiB prefix and unchanged FM1 image. Outrigger
was outside the bounded write; its previous digest remains recorded. After
runtime checks, all six fm1buddy records and the vdeck record matched with zero
CRC errors. Audit: `audit/flashes/20261123-121119-launcher-ui-f04eb737` in the
coordinating project's F: tree.

Six host cases compiled the actual authorizeSetup helper with MSVC /W4 /WX:
missing/wrong user/wrong password/valid/old key after change/new key. Entry
checks confirm GET and POST authenticate first and POST checks Origin before
saving. This test starts no listener and does not exercise the SDK HTTP parser.
Physical status confirmedv0.1.2, initial AP/open Setup, unconfigured Work Mac,
253,219 free heap and8,187,680 free PSRAM bytes. UART timer return passed.
Actual connected-LAN login and15s failed-Wi-Fi fallback remain untested.

The owner observed the setup screen. Firmware boot/status and the UART-requested
timer return to Launcher passed. Physical footer touch, brightness, configured
Wi-Fi, live Elgato images/actions and both Mac targets remain owner qualification.
The current raw image/checksum/readme is hash-verified in the SD firmware library.
