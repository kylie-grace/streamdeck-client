#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_partition.h>
#include <esp_sleep.h>
#include "board_ui.h"
#include "board_power.h"
#include "config_store.h"
#include "deck_link.h"

static_assert(WEBSOCKETS_MAX_DATA_SIZE == 32768, "Mini BMP frames require the reviewed WebSockets fork");

namespace {
constexpr const char* kVersion = "0.1.7";
AppConfig config;
DeckLink deckConnection;
// While Setup is explicitly open, serve the AP and the normal LAN interfaces.
WebServer setupServer(80);
bool setupOpen = false, reconfigure = false, touchDown = false;
bool reconfigureWifi = false, targetReconnectNeeded = false;
bool setupHotspot = false, setupShowsLan = false;
bool wifiWasConnected = false, hadWiFiConnection = false;
int heldKey = -1;
deckui::Action pendingAction = deckui::None;
String pendingCodes[2], setupMessage, lastStatus;
String pairingResults[2];
unsigned long connectingAt = 0;

bool pairingPending() { return !pendingCodes[0].isEmpty() || !pendingCodes[1].isEmpty(); }

class BoundedResponse : public Stream {
public:
    String text;
    BoundedResponse() { text.reserve(2048); }
    size_t write(uint8_t value) override { return write(&value, 1); }
    size_t write(const uint8_t *data, size_t size) override {
        if (text.length() + size > 2048) return 0;
        text.concat(reinterpret_cast<const char *>(data), size);
        return size;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
};

String html(const String &text) {
    String result;
    result.reserve(text.length() + 16);
    for (char c : text) {
        if (c == '&') result += "&amp;";
        else if (c == '<') result += "&lt;";
        else if (c == '>') result += "&gt;";
        else if (c == '"') result += "&quot;";
        else if (c == '\'') result += "&#39;";
        else result += c;
    }
    return result;
}

bool authorizeSetup() {
    if (setupServer.authenticate("deck", config.apPassword.c_str())) return true;
    setupServer.requestAuthentication(BASIC_AUTH, "Freenove setup (user: deck)",
                                      "Use user deck and the setup key shown on the screen.");
    return false;
}

void setupPage() {
    if (!authorizeSetup()) return;
    String page = F("<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
                    "<title>Stream Deck setup</title><style>body{background:#101014;color:#fafafa;font:17px system-ui;max-width:640px;margin:32px auto;padding:16px}"
                    "h1{color:#ff1493}label{display:block;margin-top:18px}input,select,button{font:inherit;box-sizing:border-box;width:100%;padding:12px;margin-top:6px;border-radius:8px;border:1px solid #666;background:#222;color:white}"
                    "button{background:#c80072;border:0;margin-top:24px}small{color:#bbb}input[type=checkbox]{width:auto}</style><h1>Stream Deck setup</h1>");
    page += "<p id=setup-status role=status aria-live=polite>" + html(setupMessage) + "</p>";
    page += F("<p>Keep the screen and both Macs on your normal Wi-Fi. This setup page works on that LAN once Wi-Fi is saved; the Deck Setup hotspot is for first setup or recovery. Save each Mac's DeckBridge address and its own one-time pairing code below. Blank password/code fields keep saved values.</p><form method=post action=/save>");
    page += "<label>Wi-Fi name<input name=ssid maxlength=32 required value=\"" + html(config.ssid) + "\"></label>";
    page += F("<label>Wi-Fi password<input name=wifi_pass type=password maxlength=63 autocomplete=new-password></label><label><input name=open_network type=checkbox> This Wi-Fi has no password</label>");
    for (unsigned i = 0; i < 2; ++i) {
        String prefix = i == 0 ? "work" : "personal";
        page += "<h2>" + html(config.targets[i].name) + "</h2><label>DeckBridge IPv4 address<input name=" + prefix + "_host maxlength=15 value=\"" + html(config.targets[i].host) + "\" placeholder=192.168.1.100></label>";
        page += "<label>Browser deck port<input name=" + prefix + "_port type=number min=1 max=65535 value=" + String(config.targets[i].port) + "></label>";
        const String pairState = !pairingResults[i].isEmpty() ? pairingResults[i] :
            String(config.targets[i].token.isEmpty() ? "Not paired with this bridge" : "Bridge pairing saved");
        page += "<label>New pairing code<input name=" + prefix + "_code maxlength=16 autocomplete=off></label><small id=pair-" + String(i) + ">" + html(pairState) + "</small>";
    }
    page += "<label>Active target<select name=active><option value=0" + String(config.active == 0 ? " selected" : "") + ">Work Mac</option><option value=1" + String(config.active == 1 ? " selected" : "") + ">Personal Mac</option></select></label>";
    page += F("<p>Choose Mini (6 buttons) or MK.2 (15 buttons) in DeckBridge's Browser deck settings. A model change reconnects the screen and may need separate Elgato pairing.</p><button id=save-button>Save and connect</button></form><p>Wait for pairing results, then tap Done on the screen to return to your deck.</p>"
              "<script>(()=>{let timer,closed=false,failures=0;const status=document.getElementById('setup-status');"
              "async function poll(){if(closed)return;const controller=new AbortController();const timeout=setTimeout(()=>controller.abort(),3500);"
              "try{const response=await fetch('/status',{cache:'no-store',credentials:'same-origin',signal:controller.signal});"
              "if(!response.ok){if([401,403,404].includes(response.status))closed=true;throw new Error('status');}"
              "const result=await response.json();failures=0;status.textContent=result.message;"
              "result.targets.forEach((target,index)=>{const label=document.getElementById('pair-'+index);if(label)label.textContent=target.pending?'Pairing pending...':target.message||(target.tokenPresent?'Bridge pairing saved':'Not paired with this bridge');});"
              "document.getElementById('save-button').disabled=!!result.pending;if(!result.setupOpen){closed=true;status.textContent='Setup closed. Tap Setup on the screen to reopen it.';}"
              "}catch(error){if(++failures>=3)closed=true;status.textContent=closed?'Setup is unavailable or closed. Tap Setup on the screen and reopen this page.':'Waiting for the screen...';}"
              "finally{clearTimeout(timeout);}if(!closed)timer=setTimeout(poll,1000);}"
              "window.addEventListener('pagehide',()=>{closed=true;clearTimeout(timer);});poll();})();</script></html>");
    setupServer.sendHeader("Cache-Control", "no-store");
    setupServer.sendHeader("X-Content-Type-Options", "nosniff");
    setupServer.send(200, "text/html; charset=utf-8", page);
}

void statusPage() {
    if (!authorizeSetup()) return;
    JsonDocument status;
    status["message"] = setupMessage;
    status["setupOpen"] = setupOpen;
    status["pending"] = reconfigure || pairingPending();
    JsonArray targets = status["targets"].to<JsonArray>();
    for (unsigned i = 0; i < 2; ++i) {
        JsonObject target = targets.add<JsonObject>();
        target["tokenPresent"] = !config.targets[i].token.isEmpty();
        target["pending"] = !pendingCodes[i].isEmpty();
        target["message"] = pairingResults[i];
    }
    String body;
    serializeJson(status, body);
    setupServer.sendHeader("Cache-Control", "no-store");
    setupServer.sendHeader("X-Content-Type-Options", "nosniff");
    setupServer.send(200, "application/json; charset=utf-8", body);
}

void savePage() {
    if (!authorizeSetup()) return;
    setupServer.sendHeader("Cache-Control", "no-store");
    // A browser cross-origin form cannot reconfigure the device silently.
    if (setupServer.hasHeader("Origin")) {
        const String origin = setupServer.header("Origin");
        if (origin != "http://" + setupServer.hostHeader()) {
            setupServer.send(403, "text/plain", "Open setup directly on this device.");
            return;
        }
    }
    if (reconfigure || pairingPending()) {
        setupServer.send(409, "text/plain", "Pairing or setup is pending. Wait for the result before saving again.");
        return;
    }
    AppConfig next = config;
    next.ssid = setupServer.arg("ssid");
    String password = setupServer.arg("wifi_pass");
    if (next.ssid.isEmpty() || next.ssid.length() > 32 || password.length() > 63) {
        setupServer.send(400, "text/plain", "Check the Wi-Fi name and password length.");
        return;
    }
    if (!password.isEmpty()) next.password = password;
    if (setupServer.hasArg("open_network")) next.password = "";
    String codes[2];
    for (unsigned i = 0; i < 2; ++i) {
        const String prefix = i == 0 ? "work" : "personal";
        const String host = setupServer.arg(prefix + "_host");
        const long port = setupServer.arg(prefix + "_port").toInt();
        IPAddress address;
        if ((!host.isEmpty() && (!address.fromString(host) || address == IPAddress(0, 0, 0, 0))) || port < 1 || port > 65535) {
            setupServer.send(400, "text/plain", "Use a valid bridge IPv4 address and port.");
            return;
        }
        if (host != next.targets[i].host || port != next.targets[i].port) next.targets[i].token = "";
        next.targets[i].host = host;
        next.targets[i].port = port;
        codes[i] = setupServer.arg(prefix + "_code");
        codes[i].trim();
        if (codes[i].length() > 16 || (!codes[i].isEmpty() && host.isEmpty())) {
            setupServer.send(400, "text/plain", "Add the bridge address for each pairing code.");
            return;
        }
    }
    next.active = setupServer.arg("active") == "1" ? 1 : 0;
    const bool wifiChanged = next.ssid != config.ssid || next.password != config.password;
    if (!saveConfig(next)) {
        setupServer.send(500, "text/plain", "Could not save setup. Existing setup remains available.");
        return;
    }
    config = next;
    pendingCodes[0] = codes[0];
    pendingCodes[1] = codes[1];
    for (unsigned i = 0; i < 2; ++i)
        pairingResults[i] = codes[i].isEmpty() ? "" : "Pairing queued";
    reconfigureWifi = wifiChanged || WiFi.status() != WL_CONNECTED;
    reconfigure = true;
    setupMessage = reconfigureWifi ? "Saved. Connecting to Wi-Fi; pairing results will appear here." :
        pairingPending() ? "Saved. Pairing queued; wait for the result below." : "Saved. Tap Done on the screen to open your deck.";
    setupServer.sendHeader("Location", "/");
    setupServer.send(303, "text/plain", "Saved. Open setup to view progress.");
}

void stopHeldKey() {
    if (heldKey >= 0) deckConnection.key(heldKey, false);
    heldKey = -1;
    pendingAction = deckui::None;
}

void showSetupAddress() {
    setupShowsLan = WiFi.status() == WL_CONNECTED;
    lastStatus = "";
    if (!setupShowsLan && !setupHotspot) {
        deckui::status("Connecting to Wi-Fi", "Setup will reopen if connection fails.",
                       config.targets[config.active].name.c_str(), "Please wait...");
        return;
    }
    const String detail = "User: deck   Key: " + config.apPassword +
        (setupMessage.isEmpty() ? "" : "\n" + setupMessage);
    const String address = setupShowsLan ? "Open http://" + WiFi.localIP().toString()
                                        : "Open http://192.168.4.1";
    deckui::status(setupShowsLan ? "Setup on your Wi-Fi" : "Connect to Deck Setup",
                   detail.c_str(), config.targets[config.active].name.c_str(), address.c_str());
}

void startSetupHotspot() {
    if (setupHotspot) return;
    WiFi.mode(WIFI_AP_STA);
    setupHotspot = WiFi.softAP("Deck Setup", config.apPassword.c_str());
}

void showSetup() {
    stopHeldKey();
    deckConnection.stop();
    if (WiFi.status() != WL_CONNECTED) startSetupHotspot();
    if (!setupOpen) {
        static const char *headers[] = {"Origin"};
        setupServer.collectHeaders(headers, 1);
        setupServer.begin();
        setupOpen = true;
    }
    deckui::setupMode(true);
    showSetupAddress();
}

void connectTarget() {
    stopHeldKey();
    deckConnection.stop();
    targetReconnectNeeded = false;
    lastStatus = "";
    const auto &target = config.targets[config.active];
    if (!target.host.isEmpty() && !target.token.isEmpty()) deckConnection.begin(target, config.clientId);
}

void connectWiFi() {
    deckConnection.stop();
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(setupHotspot ? WIFI_AP_STA : WIFI_STA);
    WiFi.begin(config.ssid.c_str(), config.password.c_str());
    connectingAt = millis();
    hadWiFiConnection = false;
    lastStatus = "";
}

bool closeSetup() {
    if (!setupOpen) return true;
    if (reconfigure || pairingPending()) {
        setupMessage = "Pairing is pending. Wait for the result, then tap Done.";
        showSetupAddress();
        return false;
    }
    if (WiFi.status() != WL_CONNECTED) {
        setupMessage = "Waiting for Wi-Fi. Check setup in your browser.";
        showSetupAddress();
        return false;
    }
    setupServer.stop();
    if (setupHotspot) {
        WiFi.softAPdisconnect(true);
        setupHotspot = false;
        WiFi.mode(WIFI_STA);
    }
    setupOpen = false;
    deckui::setupMode(false);
    connectTarget();
    return true;
}

// Empty means success. Only fixed messages/status numbers leave this function:
// server bodies may contain credentials and must never become UI/log text.
String pairTarget(unsigned index) {
    auto &target = config.targets[index];
    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(1500);
    const String url = "http://" + target.host + ":" + String(target.port) + "/deck/api/pair";
    if (!http.begin(client, url)) return "Could not open the bridge address. Check its IPv4 address and Browser deck port.";
    http.addHeader("Content-Type", "application/json");
    JsonDocument request;
    request["shortCode"] = pendingCodes[index];
    request["name"] = "Freenove touchscreen";
    String body;
    serializeJson(request, body);
    const int code = http.POST(body);
    BoundedResponse response;
    // Decode chunked bodies too, but never retain more than 2048 bytes.
    const int received = code > 0 && http.getSize() <= 2048 ? http.writeToStream(&response) : -1;
    http.end();
    if (code <= 0) {
        return "Bridge request failed (transport " + String(code) + "). Check the Mac address, Browser deck port and shared LAN. Check the Mac paired-device list before retrying: a lost reply can still follow acceptance.";
    }
    JsonDocument result;
    const bool parsed = received > 0 && !deserializeJson(result, response.text);
    if (code == 403) {
        if (parsed && result["code"] == "invalid")
            return "The bridge rejected the code (HTTP 403). Use Pair a device under DeckBridge Settings > Browser deck, not the Elgato pairing PIN.";
        return "The bridge refused the request (HTTP 403). Check its IPv4 address and Browser deck port; this is not a confirmed wrong-code result.";
    }
    if (code == 410) return "The code expired or no pairing code is active (HTTP 410). Create a fresh code under DeckBridge Settings > Browser deck > Pair a device.";
    if (code == 429) return "The bridge temporarily limited pairing attempts (HTTP 429). Wait before trying again; do not repeatedly submit codes.";
    if (code == 409) return "The bridge has reached its paired-device limit (HTTP 409). Review the Browser deck device list before retrying.";
    if (code == 404) return "Pairing endpoint not found (HTTP 404). Check the Browser deck port; the admin port is a different service.";
    if (code != 200 && code != 201) return "Bridge pairing failed (HTTP " + String(code) + "). No new pairing was saved.";
    if (!parsed || !result["token"].is<const char *>())
        return "The server returned success but no readable pairing reply. Check the Browser deck port and paired-device list before creating another code.";
    const String token = result["token"].as<String>();
    if (token.length() < 16 || token.length() > 192)
        return "The bridge reply contained an unsupported token. Check its paired-device list before creating another code.";
    const String oldToken = target.token;
    target.token = token;
    if (!saveConfig(config)) {
        target.token = oldToken;
        return "The bridge accepted the code, but this screen could not save the pairing. Check the Mac device list before retrying.";
    }
    return "";
}

void returnToLauncher() {
    const esp_partition_t *launcher = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_TEST, nullptr);
    uint8_t magic = 0;
    if (!launcher || launcher->address != 0x10000 || esp_partition_read(launcher, 0, &magic, 1) != ESP_OK || magic != 0xE9) {
        deckui::status("Launcher unavailable", "This installation has no compatible Launcher slot.", "Stream Deck", "Use Setup to change the target");
        return;
    }
    stopHeldKey();
    deckConnection.stop();
    setupServer.stop();
    WiFi.disconnect(false);
    Serial.println("OK returning to Launcher");
    Serial.flush();
    // The existing keyboot loader enters APP_TEST on deep-sleep wake. Preserve
    // selected OTA and all other app settings; a timer avoids requiring a tap.
    esp_sleep_enable_timer_wakeup(100000);
    esp_deep_sleep_start();
}

void pollConsole() {
    static char line[48];
    static size_t length = 0;
    static bool overflow = false;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == '\r') continue;
        if (c != '\n') {
            if (length + 1 < sizeof(line)) line[length++] = c;
            else overflow = true;
            continue;
        }
        line[length] = 0;
        if (overflow) Serial.println("ERR command too long");
        else if (!strcmp(line, "launcher")) returnToLauncher();
        else if (!strcmp(line, "setup")) { showSetup(); Serial.println("OK setup opened"); }
        else if (!strcmp(line, "status")) {
            JsonDocument state;
            state["app"] = "NativeStreamDeck";
            state["version"] = kVersion;
            state["wifi"] = WiFi.status() == WL_CONNECTED;
            state["setupOpen"] = setupOpen;
            state["setupHotspot"] = setupHotspot;
            state["target"] = config.targets[config.active].name;
            state["online"] = deckConnection.online();
            state["paired"] = deckConnection.paired();
            state["columns"] = deckConnection.cols();
            state["rows"] = deckConnection.rows();
            state["state"] = deckConnection.status();
            state["freeHeap"] = ESP.getFreeHeap();
            state["freePsram"] = ESP.getFreePsram();
            const auto power = boardpower::poll();
            state["batteryInstalled"] = power.installed;
            state["batteryMv"] = power.millivolts;
            state["batteryPercentEstimate"] = power.installed ? power.percent : -1;
            state["usbDataConnected"] = power.usbDataConnected;
            state["chargingEstimate"] = power.installed && power.chargingEstimate;
            serializeJson(state, Serial);
            Serial.println();
        } else if (length) Serial.println("ERR use status, setup or launcher");
        length = 0;
        overflow = false;
    }
}
} // namespace

void setup() {
    // Select RAM radio configuration before first STA or setup-AP initialization.
    WiFi.persistent(false);
    Serial.begin(115200);
    Serial.printf("Native Stream Deck client v%s\n", kVersion);
    if (!deckui::begin()) {
        Serial.println("Display/touch initialization failed");
        while (true) delay(1000);
    }
    if (!loadConfig(config)) {
        deckui::status("Setup could not load", "Saved data was kept. Restart or use Launcher.", "Stream Deck", "");
        bool wasTouched = false;
        while (true) {
            int16_t x = 0, y = 0;
            const bool touched = deckui::readTouch(x, y);
            if (touched && !wasTouched && deckui::hitControl(x, y) == deckui::Launcher) returnToLauncher();
            wasTouched = touched;
            delay(10);
        }
    }
    setupServer.on("/", HTTP_GET, setupPage);
    setupServer.on("/status", HTTP_GET, statusPage);
    setupServer.on("/save", HTTP_POST, savePage);
    setupServer.onNotFound([]() { setupServer.send(404, "text/plain", "Not found"); });
    if (config.ssid.isEmpty()) showSetup();
    else connectWiFi();
}

void loop() {
    pollConsole();
    deckui::battery(boardpower::poll());
    if (setupOpen) setupServer.handleClient();
    if (reconfigure) {
        reconfigure = false;
        stopHeldKey();
        deckConnection.stop();
        targetReconnectNeeded = true;
        lastStatus = "";
        // Pairing/address-only saves retain an already-connected LAN session.
        if (reconfigureWifi) connectWiFi();
        reconfigureWifi = false;
    }
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    if (setupOpen && setupShowsLan != wifiConnected) showSetupAddress();
    if (!wifiConnected && wifiWasConnected) {
        stopHeldKey();
        deckConnection.stop();
        connectingAt = millis();
        lastStatus = "";
    }
    wifiWasConnected = wifiConnected;
    if (wifiConnected) {
        if (connectingAt || !hadWiFiConnection) {
            connectingAt = 0;
            targetReconnectNeeded = true;
        }
        hadWiFiConnection = true;
        for (unsigned i = 0; i < 2; ++i) {
            if (!pendingCodes[i].isEmpty()) {
                setupMessage = "Pairing " + config.targets[i].name + "...";
                pairingResults[i] = "Pairing...";
                if (setupOpen) showSetupAddress();
                const String error = pairTarget(i);
                const bool ok = error.isEmpty();
                pendingCodes[i] = "";
                pairingResults[i] = ok ? "Bridge pairing saved" : error;
                setupMessage = config.targets[i].name + (ok ? ": bridge pairing saved. Tap Done on the screen." : ": " + error);
                targetReconnectNeeded = true;
                if (setupOpen) showSetupAddress();
            }
        }
        if (!setupOpen) {
            // A freshly obtained token must reach begin(), not a stale pre-pair copy.
            if (targetReconnectNeeded && !pairingPending()) connectTarget();
            deckConnection.loop();
        }
    } else if (connectingAt && millis() - connectingAt > 15000) {
        const bool hadCodes = pairingPending();
        for (unsigned i = 0; i < 2; ++i) {
            if (!pendingCodes[i].isEmpty()) {
                pendingCodes[i] = "";
                pairingResults[i] = "Wi-Fi failed; pairing was not attempted. Enter the code again.";
            }
        }
        setupMessage = hadCodes ? "Wi-Fi connection failed; pairing was not attempted. Fix Wi-Fi and enter the code again." :
                                  "Wi-Fi connection failed. Check Wi-Fi details and save again.";
        connectingAt = 0;
        reconfigureWifi = false;
        if (setupOpen && !setupHotspot) {
            startSetupHotspot();
            showSetupAddress();
        } else if (!setupOpen && !hadWiFiConnection) showSetup();
        else if (setupOpen) showSetupAddress();
    }
    if (!setupOpen && deckConnection.online() && deckConnection.paired()) {
        if (!lastStatus.isEmpty()) stopHeldKey(); // consume a status-page gesture during recovery
        // A recovered grid replaces the offline page. Forget its render key so
        // a later outage with the same reason still removes that grid again.
        lastStatus = "";
    } else if (!setupOpen) {
        const bool wifi = WiFi.status() == WL_CONNECTED;
        const auto &target = config.targets[config.active];
        const bool configured = !target.host.isEmpty() && !target.token.isEmpty();
        const String state = !wifi ? "Wi-Fi disconnected" : !configured ? "Bridge setup needed" : String(deckConnection.status());
        if (state != lastStatus) {
            // A screen change must not carry a held key or pending Menu tap
            // into the status page's different controls. Keep touchDown until
            // lift so a still-held finger cannot become a new press there.
            stopHeldKey();
            const String address = wifi ? WiFi.localIP().toString() : "Tap Setup to configure Wi-Fi";
            const char *title = !wifi || !configured ? state.c_str() :
                                deckConnection.online() ? "Elgato unavailable" : "Stream Deck offline";
            deckui::status(title, state.c_str(), target.name.c_str(), address.c_str());
            lastStatus = state;
        }
    }

    int16_t x = 0, y = 0;
    const bool touched = deckui::readTouch(x, y);
    if (touched) {
        if (!touchDown) {
            touchDown = true;
            pendingAction = deckui::hitControl(x, y);
            if (pendingAction == deckui::None && deckConnection.online() && deckConnection.paired()) {
                heldKey = deckui::hitKey(x, y);
                if (heldKey >= 0) deckConnection.key(heldKey, true);
            }
        } else {
            if (heldKey >= 0 && deckui::hitKey(x, y) != heldKey) stopHeldKey();
            if (pendingAction != deckui::None && deckui::hitControl(x, y) != pendingAction) pendingAction = deckui::None;
        }
    } else if (touchDown) {
        const auto action = pendingAction;
        stopHeldKey();
        touchDown = false;
        if (action == deckui::SwitchTarget) {
            const auto oldTarget = config.active;
            config.active ^= 1;
            if (!saveConfig(config)) {
                config.active = oldTarget;
                deckui::status("Target could not save", "Try again or return to Launcher.", config.targets[config.active].name.c_str(), "");
            } else if (setupOpen) showSetup();
            else connectTarget();
        } else if (action == deckui::Menu) {
            // Menu opens/closes only after release, with any held key released.
            // The overlay consumes outside taps instead of passing them to keys.
            deckui::toggleMenu();
        } else if (action == deckui::Setup) {
            if (setupOpen) closeSetup();
            else showSetup();
        } else if (action == deckui::Launcher) returnToLauncher();
    }
    delay(5);
}
