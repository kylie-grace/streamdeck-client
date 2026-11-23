// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// Geometry shared by rendering, hit testing and portable host checks.
namespace deckui {
namespace layout {
constexpr int width = 480, height = 320;
constexpr int headerHeight = 36, gridTop = 42, gridBottom = 312, gap = 8;

struct Rect {
    int16_t x = 0, y = 0, w = 0, h = 0;
    bool contains(int16_t px, int16_t py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

inline bool validGrid(uint8_t cols, uint8_t rows) {
    return (cols == 3 && rows == 2) || (cols == 5 && rows == 3);
}

inline Rect keyRect(uint8_t cols, uint8_t rows, uint8_t key) {
    if (!validGrid(cols, rows) || key >= cols * rows) return {};
    const int cellWidth = (width - 16 - (cols - 1) * gap) / cols;
    const int gridHeight = gridBottom - gridTop;
    const int cellHeight = (gridHeight - (rows - 1) * gap) / rows;
    const int left = (width - (cols * cellWidth + (cols - 1) * gap)) / 2;
    const int top = gridTop + (gridHeight - (rows * cellHeight + (rows - 1) * gap)) / 2;
    return {static_cast<int16_t>(left + (key % cols) * (cellWidth + gap)),
            static_cast<int16_t>(top + (key / cols) * (cellHeight + gap)),
            static_cast<int16_t>(cellWidth), static_cast<int16_t>(cellHeight)};
}

inline Rect menuButton() { return {400, 3, 72, 30}; }
inline Rect batteryRect() { return {286, 0, 104, 35}; }
// A larger hit area includes the full header without reaching the key grid.
inline Rect menuHit() { return {392, 0, 88, 40}; }
inline Rect overlayAction(unsigned index) {
    if (index >= 3) return {};
    return {16, static_cast<int16_t>(56 + index * 78), 448, 64};
}
} // namespace layout
} // namespace deckui
