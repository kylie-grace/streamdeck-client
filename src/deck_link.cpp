// SPDX-License-Identifier: MIT
#include "deck_link.h"
#include "board_ui.h"
#include "deck_codec.h"

#include <ArduinoJson.h>
#include <JPEGDEC.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <new>
#include <string.h>

static_assert(WEBSOCKETS_MAX_DATA_SIZE >= deckcodec::MaxFrame,
              "WebSockets ESP32 frame limit must be configurable and at least 32768");

namespace {
constexpr uint32_t AckInterval = 100, PingInterval = 1000;
constexpr size_t TextLimit = 1024;
enum class Fragment { None, Binary, Text };
uint64_t wireNow() { return static_cast<uint64_t>(esp_timer_get_time()) / 1000; }
}

struct DeckLink::Impl {
    struct Slot {
        size_t length = 0;
        uint8_t format = 0;
        bool pending = false, clear = false;
    };

    WebSocketsClient socket;
    JPEGDEC jpeg;
    DeckTarget target;
    String clientId;
    Slot slots[deckcodec::MaxKeys];
    bool held[deckcodec::MaxKeys] = {};
    uint8_t* compressed = nullptr;
    uint8_t* assembly = nullptr;
    uint16_t* pixels = nullptr;
    deckcodec::Transform transform;
    deckcodec::Window<60> messages;
    deckcodec::Window<48> keyMessages; // leave capacity for ACK, ping and releaseAll
    const char* state = "Not configured";
    uint32_t frames = 0, acked = 0, lastAck = 0, lastPing = 0, lastRx = 0, opened = 0;
    uint8_t columns = 0, rowCount = 0, keyCount = 0, side = 0, nextDecode = 0, retry = 0;
    bool enabled = false, live = false, elgato = false, terminal = false, closing = false;
    bool explainFailure = false;
    Fragment fragment = Fragment::None;
    size_t assembled = 0, decodedPixels = 0;

    ~Impl() {
        enabled = false;
        socket.onEvent([](WStype_t, uint8_t*, size_t) {});
        socket.disconnect();
        heap_caps_free(compressed);
        heap_caps_free(assembly);
        heap_caps_free(pixels);
    }

    bool memory() {
        if (!compressed)
            compressed = static_cast<uint8_t*>(heap_caps_malloc(
                deckcodec::MaxKeys * deckcodec::MaxFrame, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!assembly)
            assembly = static_cast<uint8_t*>(heap_caps_malloc(
                deckcodec::MaxFrame, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!pixels)
            pixels = static_cast<uint16_t*>(heap_caps_malloc(
                deckcodec::MaxSide * deckcodec::MaxSide * sizeof(uint16_t),
                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        return compressed && assembly && pixels;
    }

    void dropHeld() {
        for (uint8_t key = 0; key < deckcodec::MaxKeys; ++key) {
            if (held[key]) deckui::pressed(key, false);
            held[key] = false;
        }
    }

    void dropFrames() {
        for (auto& slot : slots) slot = Slot{};
        fragment = Fragment::None;
        assembled = 0;
    }

    void disconnected() {
        live = elgato = false;
        dropHeld();
        dropFrames();
        if (!enabled || terminal) return;
        if (!explainFailure) state = "Reconnecting";
        const uint32_t wait = retry < 4 ? (500U << retry++) : 5000U;
        socket.setReconnectInterval(wait);
    }

    void fail(const char* reason, bool permanent) {
        state = reason;
        explainFailure = true;
        terminal = permanent;
        live = elgato = false;
        dropHeld();
        dropFrames();
        closing = true; // close outside the WebSockets receive callback
    }

    bool send(JsonDocument& doc) {
        const uint32_t now = millis();
        if (!socket.isConnected() || !messages.available(now)) return false;
        const size_t size = measureJson(doc);
        if (!size || size > TextLimit) return false;
        char text[TextLimit + 1];
        const size_t bytes = serializeJson(doc, text, sizeof(text));
        if (bytes != size || !socket.sendTXT(text, bytes)) return false;
        messages.add(now);
        return true;
    }

    bool releaseAll() {
        bool sent = true;
        if (live) {
            JsonDocument msg;
            msg["t"] = "releaseAll";
            msg["now"] = wireNow();
            sent = send(msg);
        }
        dropHeld();
        return sent;
    }

    void connected() {
        dropHeld();
        dropFrames();
        live = elgato = false;
        frames = acked = 0;
        opened = lastRx = lastPing = millis();
        lastAck = opened - AckInterval;
        state = "Authenticating";
        explainFailure = false;
        JsonDocument hello;
        hello["t"] = "hello";
        hello["v"] = 1;
        hello["token"] = target.token;
        hello["clientId"] = clientId;
        hello["now"] = wireNow();
        hello["name"] = "Freenove touchscreen";
        if (!send(hello)) fail("Connection unavailable", false);
    }

    bool layout(JsonVariantConst value) {
        if (!value.is<JsonObjectConst>()) return false;
        const JsonObjectConst obj = value.as<JsonObjectConst>();
        if (!obj["columns"].is<unsigned>() || !obj["rows"].is<unsigned>() ||
            !obj["keyCount"].is<unsigned>()) return false;
        const unsigned cols = obj["columns"].as<unsigned>(), rows = obj["rows"].as<unsigned>();
        const unsigned count = obj["keyCount"].as<unsigned>();
        if (!((cols == 3 && rows == 2 && count == 6) ||
              (cols == 5 && rows == 3 && count == 15))) return false;
        deckcodec::Transform next;
        if (!obj["imageTransform"].isNull()) {
            const auto tx = obj["imageTransform"];
            if (!tx.is<JsonObjectConst>() || !tx["rotate"].is<unsigned>() ||
                !tx["flipH"].is<bool>()) return false;
            const unsigned angle = tx["rotate"].as<unsigned>();
            if (!deckcodec::validRotation(angle)) return false;
            next.rotate = angle;
            next.flipH = tx["flipH"].as<bool>();
        } else {
            if (!obj["rotate"].is<unsigned>()) return false;
            const unsigned angle = obj["rotate"].as<unsigned>();
            if (angle != 0 && angle != 180) return false;
            next.rotate = angle;
        }
        columns = cols;
        rowCount = rows;
        keyCount = count;
        side = count == 6 ? 80 : 72;
        transform = next;
        return true;
    }

    void text(const uint8_t* bytes, size_t length) {
        if (!length || length > TextLimit) return fail("Bridge protocol error", true);
        JsonDocument msg;
        if (deserializeJson(msg, bytes, length, DeserializationOption::NestingLimit(6)) ||
            !msg.is<JsonObject>() || !msg["t"].is<const char*>())
            return fail("Bridge protocol error", true);
        const char* type = msg["t"];
        if (!strcmp(type, "bye")) {
            if (!msg["reason"].is<const char*>()) return fail("Bridge protocol error", true);
            const char* reason = msg["reason"];
            if (!strcmp(reason, "unauthorized")) return fail("Pairing token rejected", true);
            if (!strcmp(reason, "revoked")) return fail("Pairing access revoked", true);
            if (!strcmp(reason, "protocol")) return fail("Bridge protocol error", true);
            if (!strcmp(reason, "upgrade"))
                return fail(msg["reconnect"].is<bool>() && msg["reconnect"].as<bool>()
                                ? "Layout changed; reconnecting" : "Bridge protocol unsupported",
                            !(msg["reconnect"].is<bool>() && msg["reconnect"].as<bool>()));
            if (!strcmp(reason, "disabled")) return fail("Virtual deck disabled", false);
            if (!strcmp(reason, "full")) return fail("All client slots busy", false);
            if (!strcmp(reason, "timeout")) return fail("Connection timed out", false);
            return fail("Bridge protocol error", true);
        }
        if (!strcmp(type, "welcome")) {
            const JsonVariantConst brightness = msg["brightness"];
            if (!brightness.isUnbound() &&
                (!brightness.is<unsigned>() || brightness.as<unsigned>() > 100))
                return fail("Invalid bridge brightness", true);
            const uint8_t level = brightness.isUnbound() ? 100 : brightness.as<uint8_t>();
            if (live || !msg["v"].is<unsigned>() || msg["v"].as<unsigned>() != 1 ||
                !msg["paired"].is<bool>() || !layout(msg["layout"]))
                return fail("Unsupported deck layout", true);
            dropFrames();
            live = true;
            elgato = msg["paired"].as<bool>();
            retry = 0;
            socket.setReconnectInterval(500);
            state = elgato ? "Connected" : "Waiting for Elgato";
            lastPing = millis();
            deckui::brightness(level);
            // Prepare the identity while hidden and clear the prior session's
            // icons before exposing a grid. A fresh welcome supplies a snapshot.
            deckui::deck(columns, rowCount, target.name.c_str(), false);
            for (uint8_t key = 0; key < keyCount; ++key) deckui::icon(key, nullptr, 0);
            if (elgato) deckui::deck(columns, rowCount, target.name.c_str(), true);
            return;
        }
        if (!live) return fail("Bridge protocol error", true);
        if (!strcmp(type, "paired")) {
            if (!msg["value"].is<bool>()) return fail("Bridge protocol error", true);
            const bool paired = msg["value"].as<bool>();
            if (!paired && !releaseAll()) return fail("Connection unavailable", false);
            elgato = paired;
            state = paired ? "Connected" : "Waiting for Elgato";
            deckui::deck(columns, rowCount, target.name.c_str(), elgato);
        } else if (!strcmp(type, "clear")) {
            if (!msg["k"].is<unsigned>() || msg["k"].as<unsigned>() >= keyCount)
                return fail("Bridge protocol error", true);
            Slot& slot = slots[msg["k"].as<unsigned>()];
            slot.length = 0;
            slot.clear = slot.pending = true;
        } else if (!strcmp(type, "brightness")) {
            if (!msg["level"].is<unsigned>() || msg["level"].as<unsigned>() > 100)
                return fail("Invalid bridge brightness", true);
            deckui::brightness(msg["level"].as<uint8_t>());
        } else if (strcmp(type, "pong")) {
            fail("Bridge protocol error", true);
        }
    }

    void binary(const uint8_t* bytes, size_t length) {
        if (!live || length < 5 || length > deckcodec::MaxFrame || bytes[0] != 1 ||
            bytes[1] >= keyCount || bytes[2] > 1 || bytes[3] != 0 || frames == UINT32_MAX)
            return fail("Invalid icon frame", true);
        const uint8_t key = bytes[1];
        Slot& slot = slots[key];
        memcpy(compressed + key * deckcodec::MaxFrame, bytes + 4, length - 4);
        slot.length = length - 4;
        slot.format = bytes[2];
        slot.clear = false;
        slot.pending = true;
        ++frames; // Only acknowledge bytes already owned in a bounded PSRAM slot.
    }

    void event(WStype_t type, uint8_t* bytes, size_t length) {
        if (!enabled || terminal) return;
        switch (type) {
            case WStype_CONNECTED: connected(); return;
            case WStype_DISCONNECTED: disconnected(); return;
            case WStype_ERROR: fail("Connection unavailable", false); return;
            case WStype_TEXT:
            case WStype_BIN:
                lastRx = millis();
                if (fragment != Fragment::None) return fail("Bridge protocol error", true);
                if (type == WStype_TEXT) text(bytes, length);
                else binary(bytes, length);
                return;
            case WStype_FRAGMENT_TEXT_START:
            case WStype_FRAGMENT_BIN_START:
                if (fragment != Fragment::None) return fail("Bridge protocol error", true);
                fragment = type == WStype_FRAGMENT_BIN_START ? Fragment::Binary : Fragment::Text;
                assembled = 0;
                break;
            case WStype_FRAGMENT:
            case WStype_FRAGMENT_FIN:
                if (fragment == Fragment::None) return fail("Bridge protocol error", true);
                break;
            default: return; // WebSocket control ping/pong are handled by the library.
        }
        lastRx = millis();
        const size_t limit = fragment == Fragment::Text ? TextLimit : deckcodec::MaxFrame;
        if (length > limit - assembled) return fail("Icon frame too large", true);
        if (length) memcpy(assembly + assembled, bytes, length);
        assembled += length;
        if (type == WStype_FRAGMENT_FIN) {
            const Fragment completed = fragment;
            fragment = Fragment::None;
            if (completed == Fragment::Binary) binary(assembly, assembled);
            else text(assembly, assembled);
            assembled = 0;
        }
    }

    static int jpegDraw(JPEGDRAW* block) {
        auto* self = static_cast<Impl*>(block->pUser);
        if (!self || !block->pPixels || block->iBpp != 16 || block->x < 0 || block->y < 0 ||
            block->iWidth <= 0 || block->iHeight <= 0) return 0;
        for (int y = 0; y < block->iHeight; ++y) {
            for (int x = 0; x < block->iWidth; ++x) {
                const int sx = block->x + x, sy = block->y + y;
                if (sx >= self->side || sy >= self->side) continue; // padded edge MCU
                self->pixels[deckcodec::uprightIndex(self->side, sx, sy, self->transform)] =
                    block->pPixels[y * block->iWidth + x];
                ++self->decodedPixels;
            }
        }
        return 1;
    }

    bool decode(const Slot& slot, uint8_t key) {
        uint8_t* bytes = compressed + key * deckcodec::MaxFrame;
        if (slot.format == 1) {
            deckcodec::Bitmap bmp;
            if (!deckcodec::bitmap(bytes, slot.length, side, bmp)) return false;
            for (uint16_t y = 0; y < side; ++y) {
                const uint8_t* row = bytes + bmp.offset +
                    (bmp.topDown ? y : side - 1 - y) * bmp.stride;
                for (uint16_t x = 0; x < side; ++x) {
                    const uint8_t* bgr = row + x * bmp.bytesPerPixel;
                    pixels[deckcodec::uprightIndex(side, x, y, transform)] =
                        deckcodec::rgb565(bgr[2], bgr[1], bgr[0]);
                }
            }
            return true;
        }
        if (slot.length < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8 ||
            !jpeg.openRAM(bytes, static_cast<int>(slot.length), jpegDraw)) return false;
        bool good = jpeg.getWidth() == side && jpeg.getHeight() == side;
        if (good) {
            decodedPixels = 0;
            memset(pixels, 0, side * side * sizeof(uint16_t));
            jpeg.setUserPointer(this);
            jpeg.setPixelType(RGB565_LITTLE_ENDIAN);
            good = jpeg.decode(0, 0, 0) != 0 && decodedPixels == static_cast<size_t>(side) * side;
        }
        jpeg.close();
        return good;
    }

    void loop() {
        if (closing) {
            closing = false;
            socket.disconnect();
            return;
        }
        if (!enabled || terminal) return;
        if (WiFi.status() != WL_CONNECTED) {
            if (socket.isConnected()) socket.disconnect();
            disconnected();
            state = "Waiting for Wi-Fi";
            return;
        }
        socket.loop();
        if (closing) {
            closing = false;
            socket.disconnect();
            return;
        }
        if (!live) {
            if (socket.isConnected() && static_cast<uint32_t>(millis() - opened) > 4000)
                fail("Bridge handshake timed out", false);
            return;
        }
        const uint32_t now = millis();
        if (static_cast<uint32_t>(now - lastRx) > 5000) {
            fail("Bridge connection lost", false);
            return;
        }
        if (frames != acked && static_cast<uint32_t>(now - lastAck) >= AckInterval) {
            JsonDocument ack;
            ack["t"] = "ack";
            ack["n"] = frames;
            if (send(ack)) { acked = frames; lastAck = now; }
        }
        if (static_cast<uint32_t>(now - lastPing) >= PingInterval) {
            JsonDocument ping;
            ping["t"] = "ping";
            ping["now"] = wireNow();
            if (send(ping)) lastPing = now;
        }
        // One latest icon per iteration: WebSocket servicing/touch stay responsive.
        for (uint8_t checked = 0; checked < keyCount; ++checked) {
            const uint8_t key = nextDecode++ % keyCount;
            Slot slot = slots[key];
            if (!slot.pending) continue;
            slots[key].pending = false;
            if (slot.clear) deckui::icon(key, nullptr, 0);
            else if (decode(slot, key)) deckui::icon(key, pixels, side);
            else state = "Unsupported or damaged icon";
            break;
        }
    }

    void key(uint8_t key, bool down) {
        if (!live || !elgato || key >= keyCount || held[key] == down) return;
        const uint32_t now = millis();
        if (!keyMessages.available(now)) {
            if (!down && !releaseAll()) fail("Input connection lost", false);
            return; // never queue/replay a rate-limited press
        }
        JsonDocument msg;
        msg["t"] = "key";
        msg["k"] = key;
        msg["s"] = down ? "down" : "up";
        msg["now"] = wireNow();
        if (!send(msg)) {
            if (!down && !releaseAll()) fail("Input connection lost", false);
            return;
        }
        keyMessages.add(now);
        held[key] = down;
        deckui::pressed(key, down);
    }
};

DeckLink::~DeckLink() { stop(); delete impl_; }

void DeckLink::begin(const DeckTarget& target, const String& clientId) {
    stop();
    if (!impl_) impl_ = new (std::nothrow) Impl;
    if (!impl_) { fallback_ = "Not enough memory"; return; }
    Impl& p = *impl_;
    p.target = target;
    p.target.host.trim();
    p.target.name = p.target.name.substring(0, 80);
    p.clientId = clientId;
    if (p.target.host.isEmpty() || p.target.host.length() > 253 || !p.target.port ||
        p.target.host.indexOf('/') >= 0 || p.target.host.indexOf('\\') >= 0 ||
        p.target.token.isEmpty() || p.target.token.length() > 512 || clientId.isEmpty() ||
        clientId.length() > 64) { p.state = "Target setup required"; return; }
    for (unsigned i = 0; i < p.target.host.length(); ++i)
        if (static_cast<uint8_t>(p.target.host[i]) <= 32) {
            p.state = "Invalid target address";
            return;
        }
    if (!p.memory()) { p.state = "PSRAM allocation failed"; return; }
    p.enabled = true;
    p.terminal = p.closing = false;
    p.explainFailure = false;
    p.retry = 0;
    p.state = "Connecting";
    p.columns = p.rowCount = p.keyCount = 0;
    p.messages.clear();
    p.keyMessages.clear();
    p.socket.onEvent([owner = &p](WStype_t type, uint8_t* bytes, size_t length) {
        owner->event(type, bytes, length);
    });
    // This native client has no browser Origin. The library's default file://
    // header is rejected by DeckBridge's Host/Origin guard before token hello.
    p.socket.setExtraHeaders("");
    p.socket.begin(p.target.host.c_str(), p.target.port, "/deck/ws", "");
    p.socket.setReconnectInterval(500);
}

void DeckLink::loop() { if (impl_) impl_->loop(); }

void DeckLink::stop() {
    if (!impl_) return;
    Impl& p = *impl_;
    p.releaseAll();
    p.enabled = false;
    p.live = p.elgato = false;
    p.terminal = p.closing = false;
    p.socket.disconnect();
    p.dropFrames();
    p.target.token = "";
    p.state = "Stopped";
}

void DeckLink::key(uint8_t key, bool down) { if (impl_) impl_->key(key, down); }
bool DeckLink::online() const { return impl_ && impl_->live; }
bool DeckLink::paired() const { return impl_ && impl_->elgato; }
const char* DeckLink::status() const { return impl_ ? impl_->state : fallback_; }
uint8_t DeckLink::cols() const { return impl_ ? impl_->columns : 0; }
uint8_t DeckLink::rows() const { return impl_ ? impl_->rowCount : 0; }
