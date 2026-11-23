#include "config_store.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_random.h>

bool saveConfig(const AppConfig &config) {
    JsonDocument doc;
    doc["schema"] = 1;
    doc["ssid"] = config.ssid;
    doc["password"] = config.password;
    doc["client"] = config.clientId;
    doc["apPassword"] = config.apPassword;
    doc["active"] = config.active;
    for (unsigned i = 0; i < 2; ++i) {
        doc["targets"][i]["name"] = config.targets[i].name;
        doc["targets"][i]["host"] = config.targets[i].host;
        doc["targets"][i]["port"] = config.targets[i].port;
        doc["targets"][i]["token"] = config.targets[i].token;
    }
    String text;
    serializeJson(doc, text);
    if (text.length() > 4096) return false;
    Preferences prefs;
    if (!prefs.begin("vdeck", false)) return false;
    // One NVS value gives an atomic configuration replacement.
    const bool ok = prefs.putString("config", text) == text.length();
    prefs.end();
    return ok;
}

bool loadConfig(AppConfig &config) {
    config.targets[0].name = "Work Mac";
    config.targets[1].name = "Personal Mac";
    Preferences prefs;
    if (!prefs.begin("vdeck", false)) return false;
    const size_t length = prefs.getStringLength("config");
    if (length > 4096) { prefs.end(); return false; }
    String text = prefs.getString("config", "");
    prefs.end();
    if (!text.isEmpty()) {
        JsonDocument doc;
        if (deserializeJson(doc, text) || doc["schema"] != 1) return false;
        config.ssid = doc["ssid"] | "";
        config.password = doc["password"] | "";
        config.clientId = doc["client"] | "";
        config.apPassword = doc["apPassword"] | "";
        config.active = doc["active"] | 0;
        if (config.active > 1) config.active = 0;
        for (unsigned i = 0; i < 2; ++i) {
            config.targets[i].host = doc["targets"][i]["host"] | "";
            config.targets[i].port = doc["targets"][i]["port"] | 44660;
            config.targets[i].token = doc["targets"][i]["token"] | "";
        }
    }
    bool changed = text.isEmpty();
    if (config.clientId.isEmpty()) {
        char id[32];
        snprintf(id, sizeof(id), "fnk0104s-%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
        config.clientId = id;
        changed = true;
    }
    if (config.apPassword.length() < 12) {
        static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        config.apPassword = "";
        for (unsigned i = 0; i < 12; ++i) config.apPassword += alphabet[esp_random() % (sizeof(alphabet) - 1)];
        changed = true;
    }
    return !changed || saveConfig(config);
}
