// SPDX-License-Identifier: MIT
#pragma once

// Portable helper retained verbatim from Launcher0098336; see the pinned
// provenance and MIT notice in third_party/launcher-battery/README.md.
#include "launcher_battery_status.h"

namespace boardpower {
struct Status : LauncherBatteryStatus {
    bool installed = false; // Launcher-owned explicit choice, not an ADC sensor
};

// Call only on the Arduino loop thread. Samples at most once per second and
// reads launcher/batInstalled read-only once at startup; never changes NVS.
Status poll();
} // namespace boardpower
