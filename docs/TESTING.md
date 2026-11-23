# Verification

Initial implementation. Source review, successful compilation and physical
operation are distinct. Do not infer Mac/Elgato compatibility from bridge tests.
The parent project records actual builds, hashes, device observations and pending
tests in its STATUS and evidence directory.

Host baseline: upstream DeckBridge502c1fb passes46 focused Node-adapter tests
(virtual driver8, pure deck17, pure client21). This verifies host logic, not this
firmware or real CORA/macOS behavior.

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
