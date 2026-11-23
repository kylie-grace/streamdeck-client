// SPDX-License-Identifier: MIT
#pragma once

#include <Arduino.h>

struct DeckTarget {
    String name;
    String host;
    String token;
    uint16_t port = 44660;
};

// Call every method from the single application/UI loop. No credentials are logged.
class DeckLink {
  public:
    DeckLink() = default;
    ~DeckLink();
    DeckLink(const DeckLink&) = delete;
    DeckLink& operator=(const DeckLink&) = delete;

    void begin(const DeckTarget& target, const String& clientId);
    void loop();
    void stop();
    void key(uint8_t key, bool down);
    bool online() const;
    bool paired() const;
    const char* status() const;
    uint8_t cols() const;
    uint8_t rows() const;

  private:
    struct Impl;
    Impl* impl_ = nullptr;
    const char* fallback_ = "Not configured";
};
