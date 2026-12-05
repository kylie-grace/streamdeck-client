# Native Stream Deck client — Freenove platform integration

This branch preserves the original project and adds a documented downstream
integration. Upstream README content remains below its entry-point link.
The guide does not change source/dependency license boundaries.

- Original source: Independent platform source
- Retained base: Not applicable; independent source
- Reviewed development head: 21af12b1b69cb3a86f03a59eac435c01d39271d9
- Qualified code checkpoint: 21af12b1b69cb3a86f03a59eac435c01d39271d9
- Root source license: MIT; dependencies/assets remain separate.

## Downstream changes and date

Modified by ESP32 Platform contributors during 2026-11-22 through 2026-12-05;
this integration/publication note was prepared 2026-12-05. Original authorship,
source history and required notices are retained.

Independent native FNK0104S application for DeckBridge. Receives dynamic button images and sends down/up events to official Elgato actions. Supports Mini/MK.2, two saved computers, protected LAN/hotspot setup, full-screen deck/Menu overlay, unavailable-state handling and battery estimate. It is not a standalone macro engine or embedded browser.

## Build and source

Use `pio run -e freenove-fnk0104s` with a clean sibling `arduino-websockets` at exact commit `17fcda87117fe65abb1b5b1315fed80ee125dfdb`. Read [build](docs/BUILD.md), [hardware/UI](docs/HARDWARE_UI.md), [dependencies](docs/DEPENDENCIES.md) and [tests](docs/TESTING.md). The qualified preflight intentionally rejects a different sibling HEAD.

The maintained workstation builds are recorded; a fresh external developer
machine has not been qualified. A documentation/notice-only publication commit
is not a new firmware build or physical result.

## Integration and data ownership

Keep vdeck configuration/pairing private. Menu → Launcher releases held keys and uses the checked existing timer-wake boot contract. Preserve the borrowed Launcher battery helper MIT notice. Battery percentages and charging are estimates; powered OTG may not present USB data.

On managed firmware install only a measured/checksummed ESP32-S3 raw app through
Launcher after verified current flash/SD backups and live ownership checks.
Never substitute a generated factory image, bootloader or partition table.
Use dynamic allocation rather than reserving all remaining flash for an app.

## Qualification

Installed v0.1.7; Work Mac pairing/grid display reported; detailed actions/holds/profile/outage and Intel cases pending.

Source inspection, host tests, successful compilation, ROM image verification
and actual hardware/owner use are distinct. Detailed pedal/update/store, second
Mac, outage/hold/profile and full-image restoration checks must not be inferred
from another result. Public binary/license clearance is separate from source
publication. No private backups, runtime pairing state or test ZIPs are included
as approved public artifacts.
