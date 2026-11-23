# Source and dependency register

Own client code is MIT. Reused libraries retain their own licenses and notices;
this file does not relicense linked code or claim a complete distribution audit.

| Component | Pin | Source notice |
| --- | --- | --- |
| DisplayDrivers |79d2dc757d0684a3f63ab027920edd152972f93f| MIT; bmorcelli |
| Arduino_GFX |2ef1b8f958818b4cba66728df4c2f78bb77f0321| Adafruit BSD notice; preserve bundled notices |
| SensorLib |19a338eb271ef0ab6ad271a934cbfb2cd20086c6| MIT plus bundled Bosch BSD notices |
| ArduinoJson7.4.3 |869d440274019939d8f03f5324108d1694e5118a| MIT |
| JPEGDEC1.2.7 |bb221e8c49495edbb67525ddf3fd942f5b71c1da| Apache-2.0 |
| arduinoWebSockets2.7.2 + guard |17fcda87117fe65abb1b5b1315fed80ee125dfdb| LGPL-2.1-or-later header; original LICENSE retained |
| Arduino/ESP-IDF SDK | platform55.03.39/custom SDK pinned in platformio.ini | Retain all component notices and source provenance |

WebSockets upstream: https://github.com/Links2004/arduinoWebSockets,
tag2.7.2 commit8d0744eb5e916ec646d83bd1ffed5f643aab04d8. Private full-history
fork: https://gitea.katrax.xyz/katrax/arduino-websockets. The only change guards
the ESP maximum-frame define with #ifndef so the application can select32768.
Upstream's fixed15360-byte default rejects the19254-byte Mini BMP frame.
Defaults remain unchanged for applications that do not define the macro.

Before any public binary distribution, retain corresponding source, dependency
notices and all required LGPL relinking material, including linkable object files
and build instructions. Preserve ELF/map/build outputs privately now; an ELF alone
is not a claim that LGPL distribution requirements have been fulfilled. No public
release is currently authorized. No FM1 Buddy GPL code or Freenove noncommercial
vendor implementation/artwork was copied into this client.
# Launcher battery helper

Native0.1.6 reuses `include/battery_status.h` byte-for-byte from Launcher
`0098336d32e74f11f4b01e7ab3aeecd289c09453` as
`include/launcher_battery_status.h`. GPIO9 sampling is derived from that commit's
board interface. Both are MIT; the complete original copyright/terms and source
provenance are retained in `third_party/launcher-battery`. No GPL/FM1 code is
used. The native wrapper reads the existing Launcher battery-installed choice
read-only and adds no shared-setting writes or third-party dependency install.
