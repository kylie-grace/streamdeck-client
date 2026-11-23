// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// All calls belong to the application loop task. Network callbacks must not
// render concurrently. This module does not send key events or change boot state.
namespace deckui {
enum Action { None, SwitchTarget, Setup, Launcher };

bool begin();

// Poll the actual controller state. True repeats while a finger is down;
// false means no valid down/contact point, including lift or an I2C failure.
bool readTouch(int16_t &x, int16_t &y);

void status(const char *title, const char *detail, const char *target, const char *address);

// Keep the same footer actions; explicit Setup mode labels the middle one Done.
void setupMode(bool open);

// Bridge brightness for the visible deck. Status/setup screens stay at 100%.
// Percentages outside 0..100 are ignored; this does not persist settings.
void brightness(uint8_t percent);

// Only 3x2 and 5x3 are accepted. Same layout/target preserves received icons;
// changing either clears them. Key indices are row-major, starting at zero.
void deck(uint8_t cols, uint8_t rows, const char *target, bool paired);

// Synchronously copies an upright, host-endian RGB565 square, side <= 80.
// Null pixels or side zero clears this key. Unsupported sizes are ignored.
void icon(uint8_t key, const uint16_t *pixels, uint16_t side);
void pressed(int key, bool down);

// Status screens have no active key grid. Footer controls remain available.
int hitKey(int16_t x, int16_t y);
Action hitControl(int16_t x, int16_t y);
} // namespace deckui
