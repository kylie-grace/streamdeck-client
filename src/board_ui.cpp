// SPDX-License-Identifier: MIT
// Board facts and rotation reference: bmorcelli/Launcher (MIT),
// boards/ES3C28P/interface.cpp and src/hal/inputs/touch.cpp at 697f8f3.
// No FM1 Buddy source or GPL display/touch implementation is used here.
#include "board_ui.h"
#include "board_power.h"
#include "deck_layout.h"

#include <Arduino.h>
#include <DisplayDrivers.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <touch/TouchDrvFT6X36.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>

#if !defined(USE_ARDUINO_GFX)
#error "board_ui requires the pinned DisplayDrivers Arduino_GFX backend"
#endif

namespace deckui {
namespace {
constexpr int kWidth = layout::width, kHeight = layout::height;
constexpr int kFooterY = 268, kFooterHeight = 44;
constexpr int kFooterGap = 10;
constexpr int kMaxKeys = 15, kMaxIconSide = 80, kRowPixels = 128;
constexpr size_t kPixelsPerKey = kMaxIconSide * kMaxIconSide;
constexpr size_t kCacheBytes = kMaxKeys * kPixelsPerKey * sizeof(uint16_t);
constexpr uint16_t kBlack = 0x0000, kWhite = 0xFFFF, kPink = 0xF8B2;
constexpr uint16_t kSurface = 0x1082, kOutline = 0x3186, kMuted = 0xAD55, kGreen = 0x07D5;

using layout::Rect;

tft_display screen;
TouchDrvFT6X36 touch;
bool displayReady = false, touchReady = false, deckVisible = false, pairedState = false;
bool backlightPwm = false;
bool setupVisible = false, menuVisible = false;
uint8_t deckBrightness = 100;
uint16_t *iconCache = nullptr;
uint16_t iconSides[kMaxKeys] = {};
bool keyDown[kMaxKeys] = {};
uint16_t scanline[kRowPixels];
Rect keys[kMaxKeys];
uint8_t columns = 0, rows = 0;
char deckTarget[33] = {};
boardpower::Status batteryState;

void applyBrightness(uint8_t percent) {
    if (!displayReady) return;
    // Arduino 3.3.9 uses pin-based LEDC APIs. Same 5kHz/8-bit configuration as
    // Launcher's MIT brightness HAL; this panel's backlight is active high.
    const uint32_t duty = (static_cast<uint32_t>(percent) * 255 + 50) / 100;
    if (!backlightPwm) backlightPwm = ledcAttach(45, 5000, 8);
    if (backlightPwm && ledcWrite(45, duty)) return;
    ledcDetach(45);
    backlightPwm = ledcAttach(45, 5000, 8);
    if (backlightPwm && ledcWrite(45, duty)) return;
    // Keep recovery/setup legible if the PWM peripheral cannot be attached.
    ledcDetach(45);
    backlightPwm = false;
    pinMode(45, OUTPUT);
    digitalWrite(45, HIGH);
}

Rect footer(unsigned index) {
    constexpr int width = (kWidth - 16 - 2 * kFooterGap) / 3;
    return {static_cast<int16_t>(8 + index * (width + kFooterGap)), kFooterY, width, kFooterHeight};
}

void text(const char *value, int x, int y, uint8_t size, uint16_t color) {
    screen.setTextSize(size);
    screen.setTextColor(color);
    screen.drawString(value ? value : "", x, y);
}

void centered(const char *value, int x, int y, uint8_t size, uint16_t color) {
    screen.setTextSize(size);
    screen.setTextColor(color);
    screen.drawCentreString(value ? value : "", x, y);
}

int wrapped(const char *value, int x, int y, int width, int bottom, uint8_t size, uint16_t color) {
    if (!value) return y;
    const int limit = std::min<int>(79, width / (6 * size));
    const int lineHeight = size * 8 + 5;
    if (limit < 4) return y;
    const char *cursor = value;
    while (*cursor && y + size * 8 <= bottom) {
        while (*cursor == ' ' || *cursor == '\r') ++cursor;
        if (!*cursor) break;
        int length = 0;
        while (length < limit && cursor[length] && cursor[length] != '\n') ++length;
        if (length == limit && cursor[length] && cursor[length] != '\n') {
            for (int i = length - 1; i > 0; --i) {
                if (cursor[i] == ' ') {
                    length = i;
                    break;
                }
            }
        }
        char line[80];
        memcpy(line, cursor, length);
        line[length] = '\0';
        cursor += length;
        if (*cursor == '\n') ++cursor;
        while (*cursor == ' ' || *cursor == '\r') ++cursor;
        if (*cursor && y + lineHeight + size * 8 > bottom) {
            int end = std::min(length, limit - 3);
            memcpy(line + end, "...", 4);
        }
        text(line, x, y, size, color);
        y += lineHeight;
    }
    return y;
}

void statusHeader(const char *target, const char *state, bool paired) {
    screen.fillCircle(13, 20, 4, kPink);
    char name[25];
    snprintf(name, sizeof(name), "%s", target && *target ? target : "Stream Deck");
    text(name, 25, 12, 2, kWhite);
    screen.setTextSize(1);
    const int stateWidth = screen.textWidth(state);
    text(state, kWidth - 12 - stateWidth, 16, 1, paired ? kGreen : kMuted);
    screen.drawFastHLine(8, 41, kWidth - 16, kOutline);
}

void menuButton(const char *label) {
    const Rect box = layout::menuButton();
    screen.fillRoundRect(box.x, box.y, box.w, box.h, 6, kSurface);
    screen.drawRoundRect(box.x, box.y, box.w, box.h, 6, kPink);
    centered(label, box.x + box.w / 2, box.y + 7, 2, kWhite);
}

void drawBattery() {
    const Rect box = layout::batteryRect();
    const int x = box.x;
    screen.fillRect(box.x, box.y, box.w, box.h, kBlack);
    if (!batteryState.installed) {
        // Cell presence is declared in Launcher settings, not inferred from
        // the charger's floating rail. USB-only mode never draws capacity.
        screen.drawCircle(x + 13, 15, 8, kPink);
        screen.fillRect(x + 9, 5, 8, 11, kBlack);
        screen.drawLine(x + 13, 6, x + 13, 16, kPink);
        screen.drawLine(x + 14, 6, x + 14, 16, kPink);
        text(batteryState.usbDataConnected ? "USB" : "Power", x + 33, 7, 2, kWhite);
        text(batteryState.usbDataConnected ? "USB power" : "Battery off", x, 26, 1, kMuted);
        return;
    }
    screen.drawRoundRect(x, 8, 25, 14, 2, kPink);
    screen.fillRect(x + 25, 12, 3, 6, kPink);
    if (batteryState.percent >= 0)
        screen.fillRect(x + 3, 11, 19 * batteryState.percent / 100, 8, kPink);
    if (batteryState.chargingEstimate) {
        // MIT Launcher gauge style. The caption identifies the estimate's
        // source; this board has no readable charger-status pin.
        const int cx = x + 13, cy = 15;
        screen.fillTriangle(cx + 2, cy - 6, cx - 5, cy + 2, cx + 1, cy + 2, kBlack);
        screen.fillTriangle(cx - 2, cy + 6, cx + 5, cy - 2, cx - 1, cy - 2, kBlack);
        screen.fillTriangle(cx + 1, cy - 5, cx - 3, cy + 1, cx + 1, cy + 1, kWhite);
        screen.fillTriangle(cx - 1, cy + 5, cx + 3, cy - 1, cx - 1, cy - 1, kWhite);
    }
    char percent[7];
    if (batteryState.percent >= 0) snprintf(percent, sizeof(percent), "~%d%%", batteryState.percent);
    else snprintf(percent, sizeof(percent), "--%%");
    text(percent, x + 33, 7, 2, kWhite);
    const char *caption = batteryState.usbDataConnected ? "USB power" :
                          batteryState.chargingEstimate ? "Charging ~" : "";
    text(caption, x, 26, 1, kMuted);
}

void deckHeader() {
    screen.fillCircle(13, 13, 4, kPink);
    char name[22];
    snprintf(name, sizeof(name), "%s", *deckTarget ? deckTarget : "Stream Deck");
    if (strlen(deckTarget) >= sizeof(name)) memcpy(name + sizeof(name) - 4, "...", 4);
    text(name, 25, 4, 2, kWhite);
    text(pairedState ? "Elgato paired" : "Pair in Elgato", 25, 23, 1, pairedState ? kGreen : kMuted);
    drawBattery();
    menuButton("Menu");
    screen.drawFastHLine(8, layout::headerHeight - 1, kWidth - 16, kOutline);
}

void controls() {
    static const char *labels[] = {"Target", "Setup", "Launcher"};
    for (unsigned i = 0; i < 3; ++i) {
        const Rect box = footer(i);
        screen.fillRoundRect(box.x, box.y, box.w, box.h, 8, kSurface);
        screen.drawRoundRect(box.x, box.y, box.w, box.h, 8, kPink);
        centered(i == 1 && setupVisible ? "Done" : labels[i], box.x + box.w / 2, box.y + 14, 2, kWhite);
    }
}

void keyOutline(uint8_t key) {
    const Rect &box = keys[key];
    for (int inset = 0; inset < 3; ++inset) {
        screen.drawRoundRect(box.x + inset, box.y + inset, box.w - 2 * inset,
                             box.h - 2 * inset, 8 - inset,
                             keyDown[key] ? kPink : (inset == 0 ? kOutline : kSurface));
    }
}

void drawKey(uint8_t key) {
    const Rect &box = keys[key];
    screen.fillRoundRect(box.x, box.y, box.w, box.h, 8, kSurface);
    const uint16_t side = iconSides[key];
    if (side && iconCache) {
        const int outSide = std::min<int>(kRowPixels, std::min(box.w, box.h) - 8);
        const int left = box.x + (box.w - outSide) / 2;
        const int top = box.y + (box.h - outSide) / 2;
        const uint16_t *source = iconCache + key * kPixelsPerKey;
        // A mutable, internal-RAM row selects Arduino_TFT's bulk writePixels
        // overload. DisplayDrivers::pushImage currently falls back to pixels.
        for (int y = 0; y < outSide; ++y) {
            const int sourceY = y * side / outSide;
            for (int x = 0; x < outSide; ++x) scanline[x] = source[sourceY * side + x * side / outSide];
            screen.native()->draw16bitRGBBitmap(left, top + y, scanline, outSide, 1);
        }
    } else {
        char number[4];
        snprintf(number, sizeof(number), "%u", static_cast<unsigned>(key + 1));
        centered(number, box.x + box.w / 2, box.y + (box.h - 16) / 2, 2, kMuted);
    }
    keyOutline(key);
}

void drawDeck() {
    screen.fillScreen(kBlack);
    deckHeader();
    for (uint8_t key = 0; key < columns * rows; ++key) drawKey(key);
    screen.display(false);
    applyBrightness(deckBrightness);
}

void drawMenu() {
    screen.fillScreen(kBlack);
    text("Deck menu", 16, 9, 2, kWhite);
    menuButton("Close");
    screen.drawFastHLine(8, layout::headerHeight - 1, kWidth - 16, kOutline);
    static const char *labels[] = {"Switch Mac", "Setup", "Launcher"};
    for (unsigned i = 0; i < 3; ++i) {
        const Rect box = layout::overlayAction(i);
        screen.fillRoundRect(box.x, box.y, box.w, box.h, 8, kSurface);
        screen.drawRoundRect(box.x, box.y, box.w, box.h, 8, kPink);
        centered(labels[i], box.x + box.w / 2, box.y + 24, 2, kWhite);
    }
    screen.display(false);
    applyBrightness(100);
}
} // namespace

bool begin() {
    if (displayReady && touchReady && iconCache) return true;
    gpio_hold_dis(GPIO_NUM_45);
    gpio_hold_dis(GPIO_NUM_18);
    pinMode(10, OUTPUT);
    digitalWrite(10, HIGH);
    pinMode(1, OUTPUT);
    digitalWrite(1, HIGH); // active-low audio enable: keep audio off
    pinMode(45, OUTPUT);
    digitalWrite(45, LOW);
    if (!displayReady) {
        screen.begin();
        screen.setRotation(1);
        displayReady = screen.native() && screen.width() == kWidth && screen.height() == kHeight;
    }
    if (!displayReady) return false;
    screen.setTextWrap(false, false);
    screen.fillScreen(kBlack);
    applyBrightness(100);

    if (!touchReady) {
        Wire.begin(16, 15);
        touch.setPins(18, 17);
        touchReady = touch.begin(Wire, FT6X36_SLAVE_ADDRESS, 16, 15);
        if (touchReady) {
            touch.interruptPolling();
            touch.setThreshold(40);
        }
    }
    if (!touchReady) {
        status("Touch unavailable", "Restart the screen and try again.", nullptr, nullptr);
        return false;
    }
    if (!iconCache) {
        iconCache = static_cast<uint16_t *>(heap_caps_malloc(kCacheBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!iconCache) {
            status("Memory unavailable", "Restart the screen or return to Launcher.", nullptr, nullptr);
            return false;
        }
    }
    status("Stream Deck", "Choose Setup to connect your Mac.", nullptr, nullptr);
    return true;
}

bool readTouch(int16_t &x, int16_t &y) {
    x = y = -1;
    if (!touchReady) return false;
    const TouchPoints &points = touch.getTouchPoints();
    for (const TouchPoint &point : points) {
        if (point.event != TouchDrvFT6X36::EVENT_PUT_DOWN && point.event != TouchDrvFT6X36::EVENT_CONTACT)
            continue;
        // The controller stays in its native 320x480 orientation. Rotation 1
        // swaps X/Y and mirrors the logical Y about its zero-based last pixel.
        const int16_t px = point.y;
        const int16_t py = kHeight - 1 - point.x;
        if (px < 0 || px >= kWidth || py < 0 || py >= kHeight) continue;
        x = px;
        y = py;
        return true;
    }
    return false;
}

void status(const char *title, const char *detail, const char *target, const char *address) {
    deckVisible = false;
    menuVisible = false;
    memset(keyDown, 0, sizeof(keyDown));
    if (!displayReady) return;
    applyBrightness(100);
    screen.fillScreen(kBlack);
    statusHeader(target, "Stream Deck", false);
    int nextY = wrapped(title, 16, 67, kWidth - 32, 126, 3, kWhite);
    wrapped(detail, 16, nextY + 12, kWidth - 32, address && *address ? 212 : 250, 2, kMuted);
    if (address && *address) {
        screen.fillRoundRect(12, 224, kWidth - 24, 32, 6, kSurface);
        wrapped(address, 22, 232, kWidth - 44, 250, 2, kPink);
    }
    controls();
    screen.display(false);
}

void brightness(uint8_t percent) {
    if (percent > 100) return;
    deckBrightness = percent;
    applyBrightness(deckVisible && !menuVisible ? deckBrightness : 100);
}

void battery(const boardpower::Status &state) {
    boardpower::Status next = state;
    if (next.percent < 0 || next.percent > 100) next.percent = -1;
    const bool changed = next.installed != batteryState.installed ||
                         next.usbDataConnected != batteryState.usbDataConnected ||
                         (next.installed && (next.percent != batteryState.percent ||
                                             next.chargingEstimate != batteryState.chargingEstimate));
    batteryState = next;
    if (changed && displayReady && deckVisible && !menuVisible) {
        drawBattery();
        screen.display(false);
    }
}

void setupMode(bool open) {
    if (setupVisible == open) return;
    setupVisible = open;
    if (menuVisible) {
        menuVisible = false;
        if (displayReady && deckVisible) drawDeck();
    }
    if (displayReady && !deckVisible) {
        controls();
        screen.display(false);
    }
}

void toggleMenu() {
    if (!displayReady || !deckVisible) return;
    menuVisible = !menuVisible;
    if (menuVisible) drawMenu();
    else drawDeck();
}

void deck(uint8_t cols, uint8_t rowCount, const char *target, bool paired) {
    if (!displayReady) return;
    if (!layout::validGrid(cols, rowCount)) {
        status("Choose a layout", "Use the six-button or fifteen-button layout in Setup.", target, nullptr);
        return;
    }
    const char *name = target ? target : "";
    const bool sameDeck = columns == cols && rows == rowCount &&
                          strncmp(deckTarget, name, sizeof(deckTarget) - 1) == 0;
    if (sameDeck && deckVisible && paired) {
        const bool changed = pairedState != paired;
        pairedState = paired;
        applyBrightness(menuVisible ? 100 : deckBrightness);
        if (changed && !menuVisible) {
            screen.fillRect(0, 0, kWidth, layout::headerHeight, kBlack);
            deckHeader();
            screen.display(false);
        }
        return;
    }
    if (!sameDeck) {
        memset(iconSides, 0, sizeof(iconSides));
        memset(keyDown, 0, sizeof(keyDown));
    }
    snprintf(deckTarget, sizeof(deckTarget), "%s", name);
    columns = cols;
    rows = rowCount;
    for (uint8_t key = 0; key < columns * rows; ++key) {
        keys[key] = layout::keyRect(columns, rows, key);
    }
    pairedState = paired;
    // A live Bridge can outlast the Elgato socket. Keep its latest icon cache
    // and layout, but expose no old keys while the main loop shows status.
    deckVisible = paired;
    menuVisible = false;
    if (paired) drawDeck();
}

void icon(uint8_t key, const uint16_t *pixels, uint16_t side) {
    if (key >= kMaxKeys || !iconCache || side > kMaxIconSide) return;
    iconSides[key] = pixels ? side : 0;
    if (pixels && side) memcpy(iconCache + key * kPixelsPerKey, pixels, side * side * sizeof(uint16_t));
    if (deckVisible && !menuVisible && key < columns * rows) {
        drawKey(key);
        screen.display(false);
    }
}

void pressed(int key, bool down) {
    if (key < 0 || key >= kMaxKeys) return;
    if (keyDown[key] == down) return;
    keyDown[key] = down;
    if (deckVisible && !menuVisible && key < columns * rows) {
        keyOutline(key);
        screen.display(false);
    }
}

int hitKey(int16_t x, int16_t y) {
    if (!deckVisible || menuVisible) return -1;
    for (uint8_t key = 0; key < columns * rows; ++key) {
        if (keys[key].contains(x, y)) return key;
    }
    return -1;
}

Action hitControl(int16_t x, int16_t y) {
    static constexpr Action actions[] = {SwitchTarget, Setup, Launcher};
    if (deckVisible) {
        if (menuVisible) {
            for (unsigned i = 0; i < 3; ++i) {
                if (layout::overlayAction(i).contains(x, y)) return actions[i];
            }
            // The whole overlay consumes taps, including the gaps and Close.
            return Rect{0, 0, kWidth, kHeight}.contains(x, y) ? Menu : None;
        }
        return layout::menuHit().contains(x, y) ? Menu : None;
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (footer(i).contains(x, y)) return actions[i];
    }
    return None;
}
} // namespace deckui
