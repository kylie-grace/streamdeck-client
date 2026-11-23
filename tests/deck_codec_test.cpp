// SPDX-License-Identifier: MIT
// Portable checks: c++ -std=c++14 -Iinclude tests/deck_codec_test.cpp -o <F: output>
// Does not exercise Arduino/WebSockets/JPEGDEC or claim physical-device coverage.
#include "deck_codec.h"
#include <assert.h>
#include <vector>

static void put16(std::vector<uint8_t>& b, size_t at, uint16_t v) {
    b[at] = static_cast<uint8_t>(v); b[at + 1] = static_cast<uint8_t>(v >> 8);
}
static void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    put16(b, at, static_cast<uint16_t>(v)); put16(b, at + 2, static_cast<uint16_t>(v >> 16));
}

int main() {
    // Each row is the upright image of source [1,2;3,4]. Rotations are clockwise.
    const unsigned cases[][4] = {
        {1,2,3,4}, {3,1,4,2}, {4,3,2,1}, {2,4,1,3},
        {2,1,4,3}, {1,3,2,4}, {3,4,1,2}, {4,2,3,1},
    };
    for (unsigned reflect = 0; reflect < 2; ++reflect) {
        for (unsigned turn = 0; turn < 4; ++turn) {
            unsigned actual[4] = {};
            deckcodec::Transform tx;
            tx.rotate = static_cast<uint16_t>(turn * 90); tx.flipH = reflect != 0;
            for (uint16_t y = 0; y < 2; ++y)
                for (uint16_t x = 0; x < 2; ++x)
                    actual[deckcodec::uprightIndex(2, x, y, tx)] = y * 2 + x + 1;
            for (unsigned i = 0; i < 4; ++i) assert(actual[i] == cases[reflect * 4 + turn][i]);
        }
    }
    assert(!deckcodec::validRotation(45));
    assert(deckcodec::rgb565(255, 0, 0) == 0xF800);
    assert(deckcodec::rgb565(0, 255, 0) == 0x07E0);
    assert(deckcodec::rgb565(0, 0, 255) == 0x001F);

    for (const uint16_t side : {uint16_t(72), uint16_t(80)}) {
        std::vector<uint8_t> bytes(54 + side * side * 3);
        bytes[0] = 'B'; bytes[1] = 'M';
        put32(bytes, 2, static_cast<uint32_t>(bytes.size())); put32(bytes, 10, 54); put32(bytes, 14, 40);
        put32(bytes, 18, side); put32(bytes, 22, side); put16(bytes, 26, 1); put16(bytes, 28, 24);
        deckcodec::Bitmap bmp;
        assert(deckcodec::bitmap(bytes.data(), bytes.size(), side, bmp));
        assert(bmp.stride == side * 3 && !bmp.topDown);
        assert(!deckcodec::bitmap(bytes.data(), bytes.size() - 1, side, bmp));
        put32(bytes, 22, static_cast<uint32_t>(-static_cast<int32_t>(side)));
        assert(deckcodec::bitmap(bytes.data(), bytes.size(), side, bmp) && bmp.topDown);
        put32(bytes, 10, 40); // payload may not overlap its header
        assert(!deckcodec::bitmap(bytes.data(), bytes.size(), side, bmp));
        put32(bytes, 10, 54); put32(bytes, 30, 1); // RLE is unsupported
        assert(!deckcodec::bitmap(bytes.data(), bytes.size(), side, bmp));
        put32(bytes, 30, 0); put32(bytes, 18, 65535);
        assert(!deckcodec::bitmap(bytes.data(), bytes.size(), side, bmp));
    }
    deckcodec::Window<3> budget;
    for (unsigned i = 0; i < 3; ++i) { assert(budget.available(100)); budget.add(100); }
    assert(!budget.available(1099));
    assert(budget.available(1100));
    budget.clear();
    for (unsigned i = 0; i < 3; ++i) budget.add(UINT32_MAX - 500);
    assert(!budget.available(498));
    assert(budget.available(499));
}
