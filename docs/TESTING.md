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
   page/profile changes and model switching on the work Apple Silicon Mac and
   personal Intel Mac.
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
The owner has since accessed connected-LAN setup; bridge pairing failed. The
15s failed-Wi-Fi fallback remains untested on hardware.

The owner observed the setup screen. Firmware boot/status and the UART-requested
timer return to Launcher passed. Physical footer touch, brightness, Wi-Fi recovery,
live Elgato images/actions and both Mac targets remain owner qualification.
The current raw image/checksum/readme is hash-verified in the SD firmware library.

## v0.1.3 setup correction (installed)

The new source preserves an already-connected Wi-Fi session for code/address-only
saves, redirects successful POST saves with HTTP303 to GET `/`, and polls an
authenticated, no-store `/status`. The response contains safe progress/result
messages and token-present/pending booleans, never credentials, codes, tokens,
SSID or the screen setup key. Browser updates use `textContent`; entered form
fields are not replaced by polling. Polling ends on page close/auth failure or
repeated unavailable responses.

The middle footer reads **Done** while Setup is open, retaining Target and
Launcher. Done refuses while a save/pair request is pending or Wi-Fi is offline.
Each queued code is attempted once; results remain separately visible for both
targets until the next explicit save. Additional saves return409 while pending.
A15s Wi-Fi failure discards never-attempted codes with an explicit failure result,
retains recovery Setup/AP access and permits correcting Wi-Fi through a new save.
Closing Setup reconnects using the final saved token, after pairing processing.

Regression coverage: unchanged-credential code save without Wi-Fi.begin;
actual credential change and15s recovery; POST303/Location/no-store and refresh
without resubmission; authenticated/unauthenticated status and secret exclusion;
409 without mutation; independent target results; Done refusal and later success;
pair-complete-before-deck-begin ordering and no automatic consumed-code retry.
36 host groups execute the actual handlers/loop/pairing with real ArduinoJson
and SDK/network mocks. Generated page JavaScript syntax and six retained auth
cases pass. MSVC/W4/WX has a recorded scoped C4244 exception around the existing
range-validated port assignment. These are host checks, not radio/framing tests.

Code8887a97 built to1,288,128 bytes (22,592 bytes spare), raw SHA-256
`a0eafd362ba955128deb25ee9e30a03709f02c7c30d3db15ea45091258a0a479`.
App-only programming and independent ROM verification passed; Launcher, FM1
and Outrigger digests match before/after, full protected64 KiB prefix exact.
Neutral USB confirms0.1.3, saved Wi-Fi and Work target; UART Setup opens on LAN
without hotspot. An early status query got no response; neutral retry passed
without another reset/reflash. Actual updated browser feedback/Done and real
bridge/Elgato pairing remain unverified. Host checks do not identify the exact
cause of the owner's prior failure. The coordinating STATUS/evidence contains
the complete build/program/runtime audit and the pending owner code attempt.

The owner then tapped Done; USB confirms the live connection attempts but
repeats Reconnecting. Pinned WebSockets sends Origin:file:// by default. An
actual Mac read-only upgrade probe gets a closed connection with that header
and HTTP101 without Origin. Source4ca6a7d clears extra headers before begin
and advances to0.1.4, preserving saved pairing/schema and the bridge guard.
Build/focused regression and physical connection checks are pending; do not
infer a live deck from the upgrade-only unauthenticated probe.

The0.1.4 app-only update/independent verification passed. Neutral USB reports
Connected, online/Elgato-paired true,5x3, Work Mac and saved Wi-Fi; owner confirms
the grid. Existing saved pairing was reused, with no Mac software change. The
owner finds the15-button grid/footer too cramped; actions are not yet qualified.

## v0.1.5 deck area (installed)

The visible deck has a36px header and no permanent footer. Menu has an88x40
hit area above the key grid; it opens three large controls, and Close/outside
taps dismiss without reaching keys. Status/setup retain their large footer and
Done. Both grid sizes use y42..312: Mini cells149x131 with123px square icons,
MK.2 cells86x84 with76px icons (previously50px). Icons preserve aspect ratio.
Overlay updates retain latest icons/clear/press/paired/brightness without drawing
underneath; close repaints current data. Status/target/layout changes clear it.

Ten host groups compile the complete production board UI with recording
display/hardware stand-ins;39 exact-main/setup groups include Menu release,
drag cancellation and held-key/no-ghost behavior. Scoped MSVC C4244 exceptions
for bounded coordinate/validated-port narrowing are recorded. These checks do
not test physical fonts/SPI/touch/brightness.

Build-source3106c78 produced1,289,120-byte raw app SHA-256
`3754aa241f0bb2b2ba502f4c2c8c06af5cbaa9273fece211865f8976d271830e`,
21,600 bytes spare. App-only programming/independent verification passed with
other three app digests matching and full protected prefix unchanged. Neutral
USB after explicit restart confirms0.1.5 Connected/online/Elgato-paired, Work Mac
5x3, Setup closed; saved pairing reused without Mac changes or a new code.
Owner confirms larger appearance and Menu/Close without an underlying button
action; final neutral USB remains Connected/paired/5x3. Source/host geometry does not
establish physical readability, six-button operation or actions/hold/profile
qualification. See the coordinating STATUS and native-deck-ui-update evidence.

## v0.1.6 battery header (installed)

Reuse the pinned MIT Launcher voltage/charging helper and GPIO9/equal100K
divider sampling. Eight ADC readings at most once per second; no battery curve
change. `launcher/batInstalled` is read through NVS_READONLY once on startup,
with missing/invalid values Off. Native never writes that shared preference.
The gauge/~% and USB/rising-voltage hint occupy only the area beside Menu;
invalid readings show --%, Off shows power status without phantom capacity.
Only changed visible fields redraw that region; hidden-menu updates are cached.
Both key grids, touch routing and target/pairing schema are unchanged.

Eighteen full-board UI host groups and39 actual main/setup groups pass, including
battery bounds/repaint/cache, invalid/full/Off states and retained Menu behavior.
Nine actual ADC/NVS/USB sampler host groups also pass, with no NVS write API in
the harness. Launcher/helper and original MIT notice hashes match exactly.

Sourcee46966a builds to1,302,480 bytes, SHA-256
`c044f9c0af830e2272d9dc71611370432fcdf2ec653eb187dc9ee9ae2b556f3d`,
8,240 bytes spare. App-only programming and independent verification pass;
other three apps and the full protected prefix match. Post-restart runtime
reports0.1.6 Work Mac5x3 Connected/online/paired, shared battery choice On,
3557mV/~30%, USB data/charging hint true. Existing token reused, Mac unchanged.
Owner confirms the new icon/estimate/USB hint clearly visible beside Menu.
Percentage accuracy and battery
current/full state/runtime are not inferred from a header or successful build.
