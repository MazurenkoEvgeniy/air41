#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2cScd4x.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include "History.h"
#include "Display.h"
#include "WebUI.h"

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint32_t stationTimeout = 18000;
constexpr uint32_t accessGrace = 20000;
constexpr uint32_t networkRetry = 60000;
constexpr char accessName[] = "AIR41-SETUP";
constexpr uint8_t accessChannel = 6;
const IPAddress accessAddress(192, 168, 4, 1);

struct Settings {
    uint16_t threshold;
    uint8_t interval;
    uint8_t layout;
};
struct NetworkConfig {
    char name[33];
    char password[65];
};

History history;
PaperDisplay display;
WebServer server(80);
DNSServer dns;
Preferences preferences;
SensirionI2cScd4x sensor;

Settings settings{1000, 3, 0};
NetworkConfig savedNetwork{}, candidate{};
char formToken[33] = {};
bool settingsReady = false;
bool displayReady = false;
bool accessRunning = false;
bool accessHasClients = false;
bool stationTrying = false;
bool stationReady = false;
bool candidatePending = false;
bool candidateReceived = false;
bool mdnsRunning = false;
const char *networkMessage = "";
uint32_t stationStarted = 0;
uint32_t stationStable = 0;
uint32_t lastNetworkAttempt = 0;
uint32_t lastDnsAttempt = 0;
IPAddress previousAddress;

bool i2cReady = false;
bool sensorReady = false;
uint8_t sensorErrors = 0;
uint32_t lastSensorAttempt = 0;
uint32_t lastSensorPoll = 0;
uint32_t lastSample = 0;
uint16_t co2 = 0;
float temperature = 0;
float humidity = 0;
bool frameRequested = true;
bool colorTestRequested = false;
uint32_t lastFrame = 0;
uint32_t returnFromTest = 0;
DisplayFrame frame{};
SemaphoreHandle_t stateMutex = nullptr;

// The web task takes a bounded snapshot before sending a response.
struct StateSnapshot {
    Settings settings;
    NetworkMode mode;
    bool trying;
    bool storage;
    bool hasMeasurement;
    bool mdns;
    float temperature;
    float humidity;
    uint16_t co2;
    uint32_t ageSeconds;
    String ip;
    String ssid;
    const char *message;
};

struct PlotMinute {
    uint32_t number;
    int32_t average, low, high;
};
static PlotMinute webHistory[History::capacity];

NetworkMode networkMode() {
    if (stationReady) return NetworkMode::Station;
    if (accessRunning) return NetworkMode::AccessPoint;
    return NetworkMode::Waiting;
}

IPAddress currentIp() {
    if (stationReady) return WiFi.localIP();
    if (accessRunning) return accessAddress;
    return IPAddress();
}

void randomKey(char *target, size_t length, const char *alphabet) {
    size_t symbols = strlen(alphabet);
    for (size_t i = 0; i < length; ++i) {
        target[i] = alphabet[esp_random() % symbols];
    }
    target[length] = '\0';
}

void loadSettings() {
    settingsReady = preferences.begin("air41", false);
    if (settingsReady) {
        Settings stored{};
        if (preferences.getBytesLength("screen") == sizeof(stored)
            && preferences.getBytes("screen", &stored, sizeof(stored)) == sizeof(stored)
            && stored.threshold >= 400 && stored.threshold <= 6000
            && (stored.interval == 3 || stored.interval == 5 || stored.interval == 10)
            && stored.layout <= 1) {
            settings = stored;
        }
        if (preferences.getBytesLength("network") == sizeof(savedNetwork)) {
            preferences.getBytes("network", &savedNetwork, sizeof(savedNetwork));
            savedNetwork.name[sizeof(savedNetwork.name) - 1] = '\0';
            savedNetwork.password[sizeof(savedNetwork.password) - 1] = '\0';
        }
    }
    randomKey(formToken, 32, "0123456789abcdef");
}

void reportAccessPoint() {
    wifi_config_t config{};
    uint8_t channel = 0;
    wifi_second_chan_t secondary;
    int8_t power = 0;
    if (esp_wifi_get_config(WIFI_IF_AP, &config) == ESP_OK
        && esp_wifi_get_channel(&channel, &secondary) == ESP_OK
        && esp_wifi_get_max_tx_power(&power) == ESP_OK) {
        Serial.printf("[WiFi] AP SSID=%.*s BSSID=%s IP=%s channel=%u hidden=%u auth=%u TX=%g dBm clients=%u\n",
                      config.ap.ssid_len, reinterpret_cast<const char *>(config.ap.ssid),
                      WiFi.softAPmacAddress().c_str(), WiFi.softAPIP().toString().c_str(), channel,
                      config.ap.ssid_hidden, config.ap.authmode, power / 4.0, WiFi.softAPgetStationNum());
    } else {
        Serial.println("[WiFi] AP radio parameters unavailable");
    }
}

bool startAccessPoint() {
    lastDnsAttempt = millis();
    if (!WiFi.mode(stationTrying || stationReady ? WIFI_AP_STA : WIFI_AP)
        || !WiFi.softAP(accessName, nullptr, accessChannel, 0)
        || !WiFi.softAPConfig(accessAddress, accessAddress, IPAddress(255, 255, 255, 0))
        || WiFi.softAPIP() != accessAddress) {
        Serial.println("[WiFi] Could not start setup AP");
        return false;
    }
    accessRunning = true;
    dns.start(53, "*", accessAddress);
    frameRequested = true;
    reportAccessPoint();
    return true;
}

void beginStation(const NetworkConfig &configuration) {
    WiFi.mode(accessRunning ? WIFI_AP_STA : WIFI_STA);
    WiFi.disconnect(false, false);
    if (!accessRunning) WiFi.setHostname("air41");
    WiFi.begin(configuration.name, configuration.password[0] ? configuration.password : nullptr);
    stationStarted = lastNetworkAttempt = millis();
    stationTrying = true;
    stationReady = false;
    frameRequested = true;
    Serial.println("[WiFi] Trying stored or requested network");
}

void pollNetwork() {
    uint32_t now = millis();
    if (candidateReceived) {
        candidateReceived = false;
        candidatePending = true;
        if (mdnsRunning) {
            MDNS.end();
            mdnsRunning = false;
        }
        beginStation(candidate);
    }
    bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();

    if (stationTrying && connected) {
        stationTrying = false;
        stationReady = true;
        stationStable = now;
        previousAddress = WiFi.localIP();
        if (candidatePending) {
            if (settingsReady && preferences.putBytes("network", &candidate, sizeof(candidate)) == sizeof(candidate)) {
                savedNetwork = candidate;
                networkMessage = "";
            } else {
                networkMessage = "Подключено, но сохранить сеть не удалось.";
            }
            candidatePending = false;
        } else {
            networkMessage = "";
        }
        mdnsRunning = MDNS.begin("air41");
        if (mdnsRunning) MDNS.addService("http", "tcp", 80);
        frameRequested = true;
        Serial.printf("[WiFi] Station connected at %s; mDNS %s\n", previousAddress.toString().c_str(),
                      mdnsRunning ? "air41.local" : "off");
    } else if (stationTrying && now - stationStarted >= stationTimeout) {
        stationTrying = false;
        WiFi.disconnect(false, false);
        candidatePending = false;
        networkMessage = "Не удалось подключиться. Проверь сеть и пароль.";
        if (!accessRunning) startAccessPoint();
        else WiFi.mode(WIFI_AP);
        frameRequested = true;
    } else if (stationReady && !connected) {
        stationReady = false;
        if (mdnsRunning) {
            MDNS.end();
            mdnsRunning = false;
        }
        if (savedNetwork.name[0]) beginStation(savedNetwork);
        else if (!accessRunning) startAccessPoint();
        frameRequested = true;
    } else if (stationReady && connected && WiFi.localIP() != previousAddress) {
        previousAddress = WiFi.localIP();
        frameRequested = true;
    }

    if (stationReady && accessRunning && now - stationStable >= accessGrace) {
        dns.stop();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        accessRunning = false;
        Serial.println("[WiFi] Setup AP closed");
    }

    if (!stationReady && !stationTrying && !accessRunning && now - lastDnsAttempt >= 5000) {
        startAccessPoint();
    }
    bool hasClients = accessRunning && WiFi.softAPgetStationNum() > 0;
    if (hasClients != accessHasClients) {
        accessHasClients = hasClients;
        if (!stationReady) frameRequested = true;
        Serial.printf("[WiFi] Setup AP %s\n", hasClients ? "client joined" : "no clients");
    }
    if (accessRunning && !stationReady && !stationTrying && savedNetwork.name[0]
        && !accessHasClients && now - lastNetworkAttempt >= networkRetry) {
        beginStation(savedNetwork);
    }
}

void scanI2C() {
    Serial.println("[I2C] Scanning GPIO8/GPIO9");
    for (uint8_t address = 8; address < 0x78; ++address) {
        Wire.beginTransmission(address);
        uint8_t result = Wire.endTransmission();
        if (result == 0) Serial.printf("[I2C] ACK at 0x%02X\n", address);
        if (result == 5) break;
    }
}

bool startSensor(bool diagnostic) {
    Wire.beginTransmission(SCD41_I2C_ADDR_62);
    if (uint8_t status = Wire.endTransmission()) {
        if (diagnostic) {
            Serial.printf("[SCD41] No ACK at 0x62: %u\n", status);
            scanI2C();
        }
        return false;
    }
    sensor.begin(Wire, SCD41_I2C_ADDR_62);
    sensor.stopPeriodicMeasurement();
    int16_t result = sensor.startPeriodicMeasurement();
    Serial.printf("[SCD41] Periodic measurement %s (%d)\n", result ? "failed" : "started", result);
    return result == 0;
}

void pollSensor() {
    uint32_t now = millis();
    if (!sensorReady) {
        if (i2cReady && now - lastSensorAttempt >= 5000) {
            lastSensorAttempt = now;
            sensorReady = startSensor(false);
            sensorErrors = 0;
        }
        return;
    }
    if (now - lastSensorPoll < (sensorErrors ? 1000U : 250U)) return;
    lastSensorPoll = now;

    bool ready = false;
    int16_t result = sensor.getDataReadyStatus(ready);
    uint16_t ppm = 0;
    float t = 0, rh = 0;
    if (!result && ready) result = sensor.readMeasurement(ppm, t, rh);
    if (result) {
        if (++sensorErrors >= 3) {
            sensorReady = false;
            lastSensorAttempt = now;
        }
        Serial.printf("[SCD41] I2C error %d\n", result);
        return;
    }
    sensorErrors = 0;
    if (!ready || !ppm || !isfinite(t) || !isfinite(rh)) return;

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    bool first = co2 == 0;
    co2 = ppm;
    temperature = t;
    humidity = rh;
    lastSample = now;
    history.add(ppm, t, rh);
    if (first) frameRequested = true;
    xSemaphoreGive(stateMutex);
    Serial.printf("[SCD41] %u ppm | %.1f C | %.1f %%\n", ppm, t, rh);
}

void refreshDisplay() {
    if (!displayReady) return;
    uint32_t now = millis();
    if (returnFromTest && static_cast<int32_t>(now - returnFromTest) < 0 && !colorTestRequested) return;
    uint32_t interval = static_cast<uint32_t>(settings.interval) * 60000;
    if (!frameRequested && !returnFromTest && now - lastFrame < interval) return;

    // Give the first SCD41 sample a short window before starting a full E-paper refresh.
    if (!co2 && now < 10000 && !colorTestRequested) return;
    frame = {};
    frame.mode = networkMode();
    currentIp().toString().toCharArray(frame.ip, sizeof(frame.ip));
    if (frame.mode == NetworkMode::Waiting) frame.ip[0] = '\0';
    frame.setupHint = frame.mode == NetworkMode::AccessPoint && !accessHasClients;
    strcpy(frame.ssid, accessName);
    frame.colorTest = colorTestRequested;
    frame.layout = settings.layout;
    frame.threshold = settings.threshold;
    frame.co2 = co2;
    frame.temperature = lroundf(temperature * 100);
    frame.humidity = lroundf(humidity * 100);
    uint32_t minute = history.now();
    for (uint16_t i = 0; i < DisplayFrame::historyLength && i < minute; ++i) {
        if (const auto *point = history.at(minute - i)) {
            frame.history[DisplayFrame::historyLength - 1 - i] = point->average[History::CO2];
        }
    }
    display.show(frame);
    lastFrame = now;
    frameRequested = false;
    returnFromTest = colorTestRequested ? now + 45000 : 0;
    colorTestRequested = false;
}

String jsonQuote(const String &text) {
    String result = "\"";
    for (size_t i = 0; i < text.length(); ++i) {
        uint8_t c = text[i];
        if (c == '"' || c == '\\') {
            result += '\\';
            result += static_cast<char>(c);
        } else if (c >= 32) {
            result += static_cast<char>(c);
        } else {
            char escaped[7];
            snprintf(escaped, sizeof(escaped), "\\u%04x", c);
            result += escaped;
        }
    }
    result += '"';
    return result;
}

void sendJson(int code, const String &content) {
    server.sendHeader("Cache-Control", "no-store");
    server.send(code, "application/json; charset=utf-8", content);
}

void sendState() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    NetworkMode mode = networkMode();
    StateSnapshot state{settings, mode, stationTrying, history.persistent(),
        co2 != 0 && millis() - lastSample < 30000, mdnsRunning, temperature, humidity, co2,
        co2 ? (millis() - lastSample) / 1000 : 0, currentIp().toString(),
        mode == NetworkMode::Station ? WiFi.SSID() : String(accessName), networkMessage};
    xSemaphoreGive(stateMutex);

    String json;
    json.reserve(480);
    json += "{\"mode\":";
    json += jsonQuote(state.mode == NetworkMode::Station ? "station" :
                      state.mode == NetworkMode::AccessPoint ? "ap" : "waiting");
    json += ",\"ip\":" + jsonQuote(state.ip) + ",\"ssid\":" + jsonQuote(state.ssid)
          + ",\"message\":" + jsonQuote(state.message) + ",\"token\":" + jsonQuote(formToken);
    json += String(",\"connecting\":") + (state.trying ? "true" : "false");
    json += String(",\"mdns\":") + (state.mdns ? "true" : "false");
    json += String(",\"persistent\":") + (state.storage ? "true" : "false");
    json += ",\"threshold\":" + String(state.settings.threshold)
          + ",\"interval\":" + String(state.settings.interval)
          + ",\"layout\":" + String(state.settings.layout)
          + ",\"age\":" + String(state.ageSeconds);
    if (state.hasMeasurement) {
        json += ",\"sample\":{\"co2\":" + String(state.co2)
             + ",\"temperature\":" + String(state.temperature, 2)
             + ",\"humidity\":" + String(state.humidity, 2) + "}";
    } else json += ",\"sample\":null";
    json += "}";
    sendJson(200, json);
}

void sendHistory() {
    uint16_t minutes = server.arg("hours") == "24" ? History::capacity : 360;
    uint8_t metric = History::CO2;
    if (server.arg("metric") == "temperature") metric = History::Temperature;
    if (server.arg("metric") == "humidity") metric = History::Humidity;

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    uint32_t newest = history.now();
    uint16_t count = 0;
    uint32_t oldest = newest >= minutes ? newest - minutes + 1 : 1;
    for (uint32_t minute = oldest; minute <= newest; ++minute) {
        if (const auto *point = history.at(minute)) {
            webHistory[count++] = {point->number, point->average[metric], point->low[metric], point->high[metric]};
        }
    }
    xSemaphoreGive(stateMutex);

    server.sendHeader("Cache-Control", "no-store");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "application/json; charset=utf-8", "");
    String chunk = "{\"now\":" + String(newest) + ",\"rows\":[";
    chunk.reserve(1024);
    for (uint16_t i = 0; i < count; ++i) {
        const auto &point = webHistory[i];
        char item[65];
        snprintf(item, sizeof(item), "%s[%lu,%ld,%ld,%ld]", i ? "," : "",
                 static_cast<unsigned long>(point.number), static_cast<long>(point.average),
                 static_cast<long>(point.low), static_cast<long>(point.high));
        chunk += item;
        if (chunk.length() > 850) {
            server.sendContent(chunk);
            chunk = "";
        }
    }
    chunk += "]}";
    server.sendContent(chunk);
    server.sendContent("");
}

bool authorizePost() {
    if (server.arg("token") == formToken) return true;
    sendJson(403, "{\"error\":\"Обнови страницу и повтори попытку.\"}");
    return false;
}

void saveScreen() {
    if (!authorizePost()) return;
    long threshold = server.arg("threshold").toInt();
    String layout = server.arg("layout");
    String interval = server.arg("interval");
    if (threshold < 400 || threshold > 6000 || (layout != "0" && layout != "1")
        || (interval != "3" && interval != "5" && interval != "10")) {
        sendJson(400, "{\"error\":\"Проверь настройки экрана.\"}");
        return;
    }
    Settings proposed{static_cast<uint16_t>(threshold), static_cast<uint8_t>(interval.toInt()),
                      static_cast<uint8_t>(layout.toInt())};
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    bool written = settingsReady && preferences.putBytes("screen", &proposed, sizeof(proposed)) == sizeof(proposed);
    if (written) {
        settings = proposed;
        frameRequested = true;
    }
    xSemaphoreGive(stateMutex);
    if (!written) {
        sendJson(500, "{\"error\":\"Не удалось сохранить настройки.\"}");
        return;
    }
    sendJson(200, "{\"ok\":true}");
}

void acceptNetwork() {
    if (!authorizePost()) return;
    String ssid = server.arg("ssid");
    String password = server.arg("password");
    bool containsNull = memchr(ssid.c_str(), 0, ssid.length()) || memchr(password.c_str(), 0, password.length());
    if (containsNull || ssid.isEmpty() || ssid.length() > 32 || password.length() > 63
        || (password.length() && password.length() < 8)) {
        sendJson(400, "{\"error\":\"Проверь имя сети и пароль Wi-Fi.\"}");
        return;
    }
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    ssid.toCharArray(candidate.name, sizeof(candidate.name));
    password.toCharArray(candidate.password, sizeof(candidate.password));
    candidateReceived = true;
    networkMessage = "";
    xSemaphoreGive(stateMutex);
    sendJson(202, "{\"ok\":true}");
}

void serveDashboard() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", WEB_UI, sizeof(WEB_UI) - 1);
}

void runWebTask(void *) {
    server.on("/", HTTP_GET, serveDashboard);
    server.on("/api/state", HTTP_GET, sendState);
    server.on("/api/history", HTTP_GET, sendHistory);
    server.on("/api/screen", HTTP_POST, saveScreen);
    server.on("/api/network", HTTP_POST, acceptNetwork);
    server.onNotFound([] {
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        bool portal = accessRunning && server.client().localIP() == accessAddress;
        xSemaphoreGive(stateMutex);
        if (portal && server.method() == HTTP_GET && !server.uri().startsWith("/api/")) {
            server.sendHeader("Location", "http://192.168.4.1/", true);
            server.send(302, "text/plain", "");
            return;
        }
        sendJson(404, "{\"error\":\"Страница не найдена.\"}");
    });
    server.begin();
    Serial.println("[HTTP] Local interface ready");
    for (;;) {
        server.handleClient();
        delay(5);
    }
}

void setup() {
    Serial.begin(115200);
    delay(1800);
    Serial.println("[AIR 41] Network dashboard");
    stateMutex = xSemaphoreCreateMutex();
    if (!stateMutex) {
        Serial.println("[AIR 41] No memory for state mutex");
        return;
    }

    loadSettings();
    history.begin();
    i2cReady = Wire.begin(SDA_PIN, SCL_PIN, 100000);
    if (i2cReady) sensorReady = startSensor(true);
    lastSensorAttempt = millis();

    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if (savedNetwork.name[0]) beginStation(savedNetwork);
    else startAccessPoint();
    displayReady = display.begin();
    if (!displayReady) Serial.println("[EPD] Could not create display task");
    if (xTaskCreate(runWebTask, "air41-http", 10240, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("[HTTP] Could not create web task");
    }
}

void loop() {
    if (!stateMutex) {
        delay(1000);
        return;
    }
    if (Serial.available()) {
        int command = Serial.read();
        if (command == 't') {
            colorTestRequested = true;
            frameRequested = true;
        } else if (command == 'a' && accessRunning) {
            reportAccessPoint();
        }
    }

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    pollNetwork();
    if (accessRunning) dns.processNextRequest();
    history.tick();
    refreshDisplay();
    xSemaphoreGive(stateMutex);
    pollSensor();
    delay(15);
}
