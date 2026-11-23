# Launcher battery helper

`include/launcher_battery_status.h` is retained byte-for-byte from
`bmorcelli/Launcher` private Freenove fork commit
`0098336d32e74f11f4b01e7ab3aeecd289c09453`, `include/battery_status.h`.
The ADC/USB sampling implementation in `src/board_power.cpp` is derived from
the same commit's `boards/ES3C28P/interface.cpp` and verified Freenove pinout.

Source history: https://gitea.katrax.xyz/katrax/launcher/commit/0098336d32e74f11f4b01e7ab3aeecd289c09453
Upstream: https://github.com/bmorcelli/Launcher

Both source files are under Launcher's MIT license. Its original copyright
notice and complete terms are retained in [LICENSE](LICENSE). The native
wrapper is MIT project source. No FM1 Buddy/GPL implementation is used.

Use the existing `launcher/batInstalled` byte read-only. There is one canonical
user choice: Launcher **Settings → Battery installed**. No second native
battery setting, cross-app write or configuration-schema migration is added.
Voltage-to-percent and USB/rising-voltage charging estimates intentionally
match Launcher; this work does not recalibrate battery capacity.
