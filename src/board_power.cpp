// SPDX-License-Identifier: MIT
// ADC/USB/estimate behavior derived from Launcher0098336,
// boards/ES3C28P/interface.cpp. Original MIT notice retained in
// third_party/launcher-battery/LICENSE. All calls run on the single loop task.
#include "board_power.h"

#include <Arduino.h>
#include <nvs.h>
#include <soc/soc_caps.h>
#if SOC_USB_SERIAL_JTAG_SUPPORTED
#include <driver/usb_serial_jtag.h>
#endif

namespace boardpower {
namespace {
constexpr uint8_t kBatteryAdc = 9;
bool initialized = false, sampled = false;
uint32_t lastSample = 0;
Status cached;
LauncherBatteryChargeEstimate estimate;

bool installedChoice() {
    nvs_handle_t handle;
    if (nvs_open("launcher", NVS_READONLY, &handle) != ESP_OK) return false;
    uint8_t value = 0;
    const bool installed = nvs_get_u8(handle, "batInstalled", &value) == ESP_OK && value == 1;
    nvs_close(handle);
    return installed;
}
} // namespace

Status poll() {
    if (!initialized) {
        pinMode(kBatteryAdc, INPUT);
        analogSetPinAttenuation(kBatteryAdc, ADC_11db);
        (void)analogReadMilliVolts(kBatteryAdc);
        cached.installed = installedChoice();
        initialized = true;
    }
    const uint32_t now = static_cast<uint32_t>(millis());
    if (!sampled || uint32_t(now - lastSample) >= 1000) {
        uint32_t sum = 0;
        for (unsigned sample = 0; sample < 8; ++sample) sum += analogReadMilliVolts(kBatteryAdc);
        // Official FNK0104S R14/R15 equal100K divider on BAT_ADC/GPIO9.
        cached.millivolts = static_cast<int>((sum * 2 + 4) / 8);
        cached.percent = launcherBatteryPercentFromMillivolts(cached.millivolts);
        cached.chargeState = LauncherBatteryStatus::ChargeState::Unknown;
        cached.usbDataConnected = false;
#if SOC_USB_SERIAL_JTAG_SUPPORTED
        cached.usbDataConnected = usb_serial_jtag_is_connected();
#endif
        // Requested USB/rising-voltage hint only; CHRG/VBUS are not sensed.
        cached.chargingEstimate = estimate.update(cached.millivolts, cached.usbDataConnected, now);
        lastSample = now;
        sampled = true;
    }
    return cached;
}
} // namespace boardpower
