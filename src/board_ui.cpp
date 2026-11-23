// SPDX-License-Identifier: MIT
// Board facts and rotation reference: bmorcelli/Launcher (MIT),
// boards/ES3C28P/interface.cpp and src/hal/inputs/touch.cpp at 697f8f3.
// No FM1 Buddy source or GPL display/touch implementation is used here.
#include "board_ui.h"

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
constexpr int kWidth = 480, kHeight = 320;
constexpr int kFooterY = 268, kFooterHeight = 44;
constexpr int kGridTop = 50, kGridHeight = 208, kGap = 10;
constexpr int kMaxKeys = 15, kMaxIconSide = 80, kRowPixels = 128;
constexpr size_t kPixelsPerKey = kMaxIconSide * kMaxIconSide;
constexpr size_t kCacheBytes = kMaxKeys * kPixelsPerKey * sizeof(uint16_t);
constexpr uint16_t kBlack = 0x0000, kWhite = 0xFFFF, kPink = 0xF8B2;
constexpr uint16_t kSurface = 0x1082, kOutline = 0x3186, kMuted = 0xAD55, kGreen = 0x07D5;

struct Rect {
    int16_t x = 0, y = 0, w = 0, h = 0;
    bool contains(int16_t px, int16_t py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

tft_display screen;
TouchDrvFT6X36 touch;
bool displayReady = false, touchReady = false, deckVisible = false, pairedState = false;
bool backlightPwm = false;
bool setupVisible = false;
uint8_t deckBrightness = 100;
uint16_t *iconCache = nullptr;
uint16_t iconSides[kMaxKeys] = {};
bool keyDown[kMaxKeys] = {};
uint16_t scanline[kRowPixels];
Rect keys[kMaxKeys];
uint8_t columns = 0, rows = 0;
char deckTarget[33] = {};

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
    constexpr int width = (kWidth - 16 - 2 * kGap) / 3;
    return {static_cast<int16_t>(8 + index * (width + kGap)), kFooterY, width, kFooterHeight};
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

void header(const char *target, const char *state, bool paired) {
    screen.fillCircle(13, 20, 4, kPink);
    char name[25];
    snprintf(name, sizeof(name), "%s", target && *target ? target : "Stream Deck");
    text(name, 25, 12, 2, kWhite);
    screen.setTextSize(1);
    const int stateWidth = screen.textWidth(state);
    text(state, kWidth - 12 - stateWidth, 16, 1, paired ? kGreen : kMuted);
    screen.drawFastHLine(8, 41, kWidth - 16, kOutline);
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
        const int outSide = std::min<int>(kRowPixels, std::min(box.w, box.h) - 12);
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
    memset(keyDown, 0, sizeof(keyDown));
    if (!displayReady) return;
    applyBrightness(100);
    screen.fillScreen(kBlack);
    header(target, "Stream Deck", false);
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
    applyBrightness(deckVisible ? deckBrightness : 100);
}

void setupMode(bool open) {
    if (setupVisible == open) return;
    setupVisible = open;
    if (displayReady) {
        controls();
        screen.display(false);
    }
}

void deck(uint8_t cols, uint8_t rowCount, const char *target, bool paired) {
    if (!displayReady) return;
    if (!((cols == 3 && rowCount == 2) || (cols == 5 && rowCount == 3))) {
        status("Choose a layout", "Use the six-button or fifteen-button layout in Setup.", target, nullptr);
        return;
    }
    const char *name = target ? target : "";
    const bool sameDeck = columns == cols && rows == rowCount &&
                          strncmp(deckTarget, name, sizeof(deckTarget) - 1) == 0;
    if (sameDeck && deckVisible) {
        applyBrightness(deckBrightness);
        if (pairedState != paired) {
            screen.fillRect(0, 0, kWidth, 43, kBlack);
            header(target, paired ? "Elgato paired" : "Pair in Elgato", paired);
            screen.display(false);
        }
        pairedState = paired;
        return;
    }
    if (!sameDeck) {
        memset(iconSides, 0, sizeof(iconSides));
        memset(keyDown, 0, sizeof(keyDown));
    }
    snprintf(deckTarget, sizeof(deckTarget), "%s", name);
    columns = cols;
    rows = rowCount;
    const int width = (kWidth - 16 - (columns - 1) * kGap) / columns;
    const int height = (kGridHeight - (rows - 1) * kGap) / rows;
    const int left = (kWidth - (columns * width + (columns - 1) * kGap)) / 2;
    const int top = kGridTop + (kGridHeight - (rows * height + (rows - 1) * kGap)) / 2;
    screen.fillScreen(kBlack);
    header(target, paired ? "Elgato paired" : "Pair in Elgato", paired);
    for (uint8_t key = 0; key < columns * rows; ++key) {
        keys[key] = {static_cast<int16_t>(left + (key % columns) * (width + kGap)),
                     static_cast<int16_t>(top + (key / columns) * (height + kGap)),
                     static_cast<int16_t>(width), static_cast<int16_t>(height)};
        drawKey(key);
    }
    pairedState = paired;
    deckVisible = true;
    controls();
    screen.display(false);
    applyBrightness(deckBrightness);
}

void icon(uint8_t key, const uint16_t *pixels, uint16_t side) {
    if (key >= kMaxKeys || !iconCache || side > kMaxIconSide) return;
    iconSides[key] = pixels ? side : 0;
    if (pixels && side) memcpy(iconCache + key * kPixelsPerKey, pixels, side * side * sizeof(uint16_t));
    if (deckVisible && key < columns * rows) {
        drawKey(key);
        screen.display(false);
    }
}

void pressed(int key, bool down) {
    if (key < 0 || key >= kMaxKeys) return;
    if (keyDown[key] == down) return;
    keyDown[key] = down;
    if (deckVisible && key < columns * rows) {
        keyOutline(key);
        screen.display(false);
    }
}

int hitKey(int16_t x, int16_t y) {
    if (!deckVisible) return -1;
    for (uint8_t key = 0; key < columns * rows; ++key) {
        if (keys[key].contains(x, y)) return key;
    }
    return -1;
}

Action hitControl(int16_t x, int16_t y) {
    static constexpr Action actions[] = {SwitchTarget, Setup, Launcher};
    for (unsigned i = 0; i < 3; ++i) {
        if (footer(i).contains(x, y)) return actions[i];
    }
    return None;
}
} // namespace deckui
