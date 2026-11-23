# Native Stream Deck client

Read ../esp32-platform/AGENTS.md, Project_Brief.md, docs/AUTHORIZATION.md and
docs/STATUS.md. Keep project writes/caches on F: and source histories/licenses.
This is an independent native client of DeckBridge, not a standalone macro app.
Never log Wi-Fi passwords, pairing tokens, raw configuration or device identifiers.
All display/network/touch calls run on the single Arduino loop thread. Preserve
FM1/Launcher partitions; package the raw app only, never its factory image/table.
Use the coordinating build wrapper and esptool for hardware programming.
