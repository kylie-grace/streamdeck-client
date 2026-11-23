# Build

On the established workstation, dot-source the umbrella environment script in
each shell. All clones, toolchains, caches, intermediate files and artifacts
must remain under F:\ESP32Platform. Use PlatformIO6.2.0 and the pinned pioarduino
55.03.39/custom SDK already used by the qualified Launcher port.

Clone this private repository and the history-preserving WebSockets dependency
as sibling directories (use established secure Git authentication):

```text
src/streamdeck-client   feature/native-deck
src/arduino-websockets  17fcda87117fe65abb1b5b1315fed80ee125dfdb
```

Dependency origin: https://gitea.katrax.xyz/katrax/arduino-websockets.
The pre-build guard requires that exact clean dependency checkout. PlatformIO
links it with symlink://, preserving upstream history/notices without embedding
credentials in package URLs. Other dependencies are pinned public Git commits.

```powershell
. F:\ESP32Platform\src\esp32-platform\scripts\Enter-Project.ps1
& F:\ESP32Platform\src\esp32-platform\scripts\Build-Firmware.ps1 -Component StreamDeckClient
```

The wrapper requires committed source, records SHA/toolchain/artifact hashes,
and serializes builds because platforms share package paths. Equivalent target:
`python -m platformio run -e freenove-fnk0104s`. Do not use PlatformIO upload.

Only install firmware.bin through Launcher. The build partition file is metadata
for standalone compilation, never permission to replace the platform table.
Preserve original flash/SD backups, compare candidate bytes and settings, and
verify the new allocation before boot. Parent project owns hardware operations.
