// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>
#include <stdint.h>

// Transport-independent bounds/geometry helpers, also usable by host tests.
namespace deckcodec {
constexpr size_t MaxFrame = 32768;
constexpr uint8_t MaxKeys = 15;
constexpr uint16_t MaxSide = 80;

struct Transform {
    uint16_t rotate = 0;
    bool flipH = false;
};

inline bool validRotation(unsigned degrees) {
    return degrees == 0 || degrees == 90 || degrees == 180 || degrees == 270;
}

inline size_t uprightIndex(uint16_t side, uint16_t x, uint16_t y, Transform transform) {
    uint16_t tx = x, ty = y;
    switch (transform.rotate) {
        case 90: tx = side - 1 - y; ty = x; break;
        case 180: tx = side - 1 - x; ty = side - 1 - y; break;
        case 270: tx = y; ty = side - 1 - x; break;
    }
    if (transform.flipH) tx = side - 1 - tx;
    return static_cast<size_t>(ty) * side + tx;
}

inline uint16_t le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

struct Bitmap {
    size_t offset = 0, stride = 0;
    uint16_t side = 0;
    uint8_t bytesPerPixel = 0;
    bool topDown = false;
};

// Only square, uncompressed Windows BGR/BGRA bitmaps used by the deck protocol.
inline bool bitmap(const uint8_t* data, size_t length, uint16_t expected, Bitmap& out) {
    if (!data || length < 54 || length > MaxFrame || (expected != 72 && expected != 80) ||
        data[0] != 'B' || data[1] != 'M') return false;
    const uint32_t fileSize = le32(data + 2), offset = le32(data + 10), dib = le32(data + 14);
    if (dib < 40 || dib > length - 14 || offset < 14 + dib || offset > length ||
        (fileSize && (fileSize > length || fileSize < offset))) return false;
    const int32_t width = static_cast<int32_t>(le32(data + 18));
    const int32_t height = static_cast<int32_t>(le32(data + 22));
    const uint16_t bits = le16(data + 28);
    if (width != expected || (height != expected && height != -static_cast<int32_t>(expected)) ||
        le16(data + 26) != 1 || (bits != 24 && bits != 32) || le32(data + 30) != 0) return false;
    const size_t stride = (static_cast<size_t>(expected) * (bits / 8) + 3) & ~size_t(3);
    const size_t bytes = stride * expected;
    if (bytes > length - offset || (fileSize && bytes > fileSize - offset)) return false;
    out.offset = offset;
    out.stride = stride;
    out.side = expected;
    out.bytesPerPixel = static_cast<uint8_t>(bits / 8);
    out.topDown = height < 0;
    return true;
}

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint16_t>(r & 0xF8) << 8) |
           (static_cast<uint16_t>(g & 0xFC) << 3) | (b >> 3);
}

// Sliding one-second budget; unsigned subtraction also handles millis() rollover.
template <size_t Capacity> class Window {
    uint32_t times_[Capacity] = {};
    size_t head_ = 0, count_ = 0;
  public:
    void clear() { head_ = count_ = 0; }
    bool available(uint32_t now) {
        while (count_ && static_cast<uint32_t>(now - times_[head_]) >= 1000) {
            head_ = (head_ + 1) % Capacity;
            --count_;
        }
        return count_ < Capacity;
    }
    void add(uint32_t now) {
        if (!available(now)) return;
        times_[(head_ + count_) % Capacity] = now;
        ++count_;
    }
};
} // namespace deckcodec
