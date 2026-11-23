#pragma once
#include "deck_link.h"

struct AppConfig {
    String ssid, password, clientId, apPassword;
    DeckTarget targets[2];
    uint8_t active = 0;
};

bool loadConfig(AppConfig &config);
bool saveConfig(const AppConfig &config);
