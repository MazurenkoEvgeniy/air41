#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2cScd4x.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <atomic>
#include "History.h"
#include "MqttTelemetry.h"
#include "Display.h"
#include "WebUI.h"

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint32_t stationTimeout = 32000;
constexpr uint32_t stationProbeTimeout = 12000;
constexpr uint32_t minimumFrameGap = 30000;
constexpr uint32_t calibrationWait = 181000;
constexpr uint32_t accessGrace = 60000;
constexpr uint32_t networkRetry = 60000;
constexpr uint8_t accessChannel = 6;
const IPAddress accessAddress(192, 168, 4, 1);

struct Settings {
    uint16_t threshold;
    uint8_t interval;
    uint8_t layout;
    uint16_t watchThreshold;
    int16_t temperatureOffset;
    CustomScreen custom{};
};

enum class Calibration : uint8_t { Idle, Preparing, Queued, Running, Done, Failed, RestartFailed };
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

Settings settings{1000, 3, 0, 800, 0};
Exceedance exceedance;
uint32_t firstForecastMinute = 0;
Calibration calibration = Calibration::Idle;
uint32_t calibrationStarted = 0;
uint16_t calibrationTarget = 0;
int16_t calibrationCorrection = 0;
NetworkConfig savedNetwork{}, candidate{};
MqttSettings mqttSettings;
MqttTelemetry mqtt;
uint32_t mqttRevision = 0;
NetworkConfig stationTarget{};
char formToken[33] = {};
bool settingsReady = false;
bool displayReady = false;
bool accessRunning = false;
bool accessHasClients = false;
bool accessDashboardSeen = false;
bool stationTrying = false;
bool stationReady = false;
bool stationSaved = false;
bool candidatePending = false;
bool candidateReceived = false;
bool pendingStored = false;
bool mdnsRunning = false;
bool stationProbing = false;
bool stationPinned = false;
bool targetSeen = false;
bool listScanning = false;
String networkList = "[]";
const char *networkMessage = "";
uint32_t stationStarted = 0;
uint32_t stationStable = 0;
uint32_t lastNetworkAttempt = 0;
uint32_t lastDnsAttempt = 0;
IPAddress previousAddress;
std::atomic<uint8_t> disconnectReason{0};
std::atomic<bool> stationAssociated{false};

bool i2cReady = false;
std::atomic<bool> sensorReady{false};
uint8_t sensorErrors = 0;
uint32_t lastSensorAttempt = 0;
uint32_t lastSensorPoll = 0;
uint32_t lastSample = 0;
uint16_t co2 = 0;
float rawTemperature = 0;
float temperature = 0;
float humidity = 0;
bool frameRequested = true;
bool colorTestRequested = false;
uint32_t lastFrame = 0;
uint32_t returnFromTest = 0;
uint32_t forceQrUntil = 0;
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
    bool pending;
    bool networkSaved;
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

bool readNetwork(const char *key, NetworkConfig &value) {
    value = {};
    return preferences.getBytesLength(key) == sizeof(value)
        && preferences.getBytes(key, &value, sizeof(value)) == sizeof(value)
        && value.name[0] && !value.name[sizeof(value.name) - 1]
        && !value.password[sizeof(value.password) - 1];
}

bool storeNetwork(const char *key, const NetworkConfig &value) {
    if (!settingsReady || preferences.putBytes(key, &value, sizeof(value)) != sizeof(value)) return false;
    NetworkConfig check{};
    return readNetwork(key, check) && memcmp(&check, &value, sizeof(value)) == 0;
}

bool readMqttSettings(MqttSettings &value) {
    return preferences.getBytesLength("mqtt-v1") == sizeof(value)
        && preferences.getBytes("mqtt-v1", &value, sizeof(value)) == sizeof(value)
        && value.port && value.enabled <= 1 && (!value.enabled || value.host[0]) && value.topic[0]
        && !value.host[sizeof(value.host) - 1] && !value.topic[sizeof(value.topic) - 1]
        && !value.username[sizeof(value.username) - 1] && !value.password[sizeof(value.password) - 1];
}

bool validScreen(const Settings &value) {
    return value.threshold >= 400 && value.threshold <= 6000
        && value.watchThreshold >= 300 && value.watchThreshold < value.threshold
        && (value.interval == 3 || value.interval == 5 || value.interval == 10 || value.interval == 15)
        && value.layout <= 3 && value.custom.valid() && value.temperatureOffset >= -1000 && value.temperatureOffset <= 1000;
}

void loadSettings() {
    settingsReady = preferences.begin("air41", false);
    if (settingsReady) {
        Settings stored{};
        if (preferences.getBytesLength("screen-v3") == sizeof(stored)
            && preferences.getBytes("screen-v3", &stored, sizeof(stored)) == sizeof(stored)
            && validScreen(stored)) {
            settings = stored;
        } else {
            struct ScreenV2 { uint16_t high; uint8_t interval, layout; uint16_t watch; int16_t offset; } previous{};
            if (preferences.getBytesLength("screen-v2") == sizeof(previous)
                && preferences.getBytes("screen-v2", &previous, sizeof(previous)) == sizeof(previous)) {
                stored = {previous.high, previous.interval, previous.layout, previous.watch, previous.offset};
                if (validScreen(stored)) settings = stored;
            } else {
                struct LegacyScreen { uint16_t high; uint8_t interval, layout; } legacy{};
                if (preferences.getBytesLength("screen") == sizeof(legacy)
                    && preferences.getBytes("screen", &legacy, sizeof(legacy)) == sizeof(legacy)
                    && legacy.high >= 400) {
                    stored = {legacy.high, legacy.interval, legacy.layout,
                              min<uint16_t>(800, legacy.high - 1), 0};
                    if (validScreen(stored)) settings = stored;
                }
            }
        }
        if (!readNetwork("network", savedNetwork)) savedNetwork = {};
        pendingStored = readNetwork("wifi-pending", candidate);
        if (!readMqttSettings(mqttSettings)) mqttSettings = MqttSettings{};
    }
    Serial.printf("[NVS] Available=%u saved Wi-Fi=%u pending Wi-Fi=%u display=%u\n",
                  settingsReady, savedNetwork.name[0] != '\0', pendingStored, settings.layout);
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
    accessDashboardSeen = false;
    WiFi.setSleep(false);
    if (!dns.start(53, "*", accessAddress)) Serial.println("[WiFi] Captive DNS did not start");
    frameRequested = true;
    reportAccessPoint();
    return true;
}

void stationEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
        stationAssociated.store(true);
        disconnectReason.store(0);
        Serial.printf("[WiFi] Associated on channel %u; waiting for DHCP\n", info.wifi_sta_connected.channel);
        return;
    }
    stationAssociated.store(false);
    uint8_t reason = info.wifi_sta_disconnected.reason;
    if (reason != WIFI_REASON_ASSOC_LEAVE && reason != WIFI_REASON_AUTH_LEAVE) {
        disconnectReason.store(reason);
    }
}

const char *stationFailure(uint8_t reason) {
    switch (reason) {
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
            return targetSeen
                ? "Сеть видна, но роутер не принял подключение. Проверь тип защиты и пароль."
                : "ESP32 не видит эту сеть. Выбери её из списка 2,4 ГГц или проверь имя.";
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
            return "Не найдено совместимое подключение. Проверь тип защиты и пароль сети.";
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
            return "Роутер не принял подключение. Проверь пароль Wi-Fi и тип защиты.";
        case WIFI_REASON_AUTH_EXPIRE:
        case WIFI_REASON_ASSOC_EXPIRE:
        case WIFI_REASON_ASSOC_FAIL:
            return "Истекло время согласования с роутером. ESP32 повторит подключение к сохранённой сети.";
        default:
            return stationAssociated.load()
                ? "ESP32 подключилась к роутеру, но не получила IP. Проверь DHCP."
                : "ESP32 не смогла установить связь с роутером.";
    }
}

void failStation(const char *message) {
    stationTrying = false;
    stationProbing = false;
    candidatePending = false;
    networkMessage = message;
    WiFi.disconnect(false, false);
    if (!accessRunning) startAccessPoint();
    else WiFi.mode(WIFI_AP);
    frameRequested = true;
}

void connectToTarget(uint8_t channel, const uint8_t *bssid = nullptr) {
    stationStarted = millis();
    stationPinned = bssid != nullptr;
    stationAssociated.store(false);
    disconnectReason.store(0);
    WiFi.setScanMethod(stationPinned ? WIFI_FAST_SCAN : WIFI_ALL_CHANNEL_SCAN);
    if (!WiFi.STA.connect(stationTarget.name,
                          stationTarget.password[0] ? stationTarget.password : nullptr, channel, bssid)) {
        failStation("Не удалось начать подключение. Проверь настройки и повтори попытку.");
        return;
    }
    Serial.printf("[WiFi] Trying requested network: %s, channel hint=%u\n",
                  stationPinned ? "scanned access point" : "all channels", channel);
}

void beginStation(const NetworkConfig &configuration, bool stationOnly) {
    stationTarget = configuration;
    stationStarted = lastNetworkAttempt = millis();
    stationTrying = true;
    stationProbing = false;
    stationPinned = false;
    targetSeen = false;
    stationReady = false;
    stationSaved = false;
    frameRequested = true;
    if (!WiFi.mode(accessRunning && !stationOnly ? WIFI_AP_STA : WIFI_STA) || !WiFi.STA.begin()) {
        failStation("Не удалось запустить Wi-Fi ESP32. Попробуй снова.");
        return;
    }
    if (stationOnly && accessRunning) {
        dns.stop();
        accessRunning = false;
    }
    WiFi.setSleep(false);
    if (WiFi.STA.connected()) WiFi.STA.disconnect(false, 1000);
    disconnectReason.store(0);
    stationAssociated.store(false);
    stationProbing = WiFi.scanNetworks(true, true, false, 240, 0, stationTarget.name) == WIFI_SCAN_RUNNING;
    if (!stationProbing) connectToTarget(0);
}

void pollTargetScan() {
    if (!stationProbing) return;
    int16_t count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return;
    stationProbing = false;
    uint8_t channel = 0;
    uint8_t bssid[6]{};
    int32_t strength = -128;
    for (int16_t i = 0; i < count && i < 255; ++i) {
        if (WiFi.SSID(i) != stationTarget.name || WiFi.RSSI(i) <= strength) continue;
        if (!WiFi.BSSID(i, bssid)) continue;
        channel = WiFi.channel(i);
        strength = WiFi.RSSI(i);
        targetSeen = true;
    }
    Serial.printf("[WiFi] Target scan: found=%u channel=%u RSSI=%ld count=%d\n",
                  targetSeen, channel, static_cast<long>(strength), count);
    WiFi.scanDelete();
    connectToTarget(channel, targetSeen ? bssid : nullptr);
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
        if (!accessRunning) startAccessPoint();
        beginStation(candidate, false);
    }
    pollTargetScan();
    bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();

    if (stationTrying && !stationProbing && connected) {
        stationTrying = false;
        stationReady = true;
        stationStable = now;
        previousAddress = WiFi.localIP();
        if (candidatePending) {
            if (storeNetwork("network", candidate)) {
                savedNetwork = candidate;
                stationSaved = true;
                pendingStored = !preferences.remove("wifi-pending");
                networkMessage = pendingStored ? "Сеть сохранена. Не удалось очистить запись проверки." : "";
                Serial.println("[NVS] Verified working Wi-Fi saved");
            } else {
                networkMessage = "Подключено, но сохранить сеть не удалось.";
            }
            candidatePending = false;
        } else {
            stationSaved = true;
            networkMessage = "";
        }
        mdnsRunning = MDNS.begin("air41");
        if (mdnsRunning) MDNS.addService("http", "tcp", 80);
        frameRequested = true;
        Serial.printf("[WiFi] Station connected at %s; mDNS %s\n", previousAddress.toString().c_str(),
                      mdnsRunning ? "air41.local" : "off");
    } else if (stationTrying && stationPinned && !stationAssociated.load()
               && millis() - stationStarted >= stationProbeTimeout) {
        Serial.printf("[WiFi] Scanned access point did not associate (reason=%u); trying all channels\n",
                      disconnectReason.load());
        WiFi.disconnect(false, false);
        connectToTarget(0);
    } else if (stationTrying && millis() - stationStarted >= stationTimeout) {
        uint8_t reason = disconnectReason.load();
        Serial.printf("[WiFi] Station timed out; disconnect reason=%u\n", reason);
        if (accessRunning && !WiFi.softAPgetStationNum()) {
            Serial.println("[WiFi] Retrying without the setup AP");
            beginStation(stationTarget, true);
        } else {
            failStation(stationFailure(reason));
        }
    } else if (stationReady && !connected) {
        stationReady = false;
        if (mdnsRunning) {
            MDNS.end();
            mdnsRunning = false;
        }
        if (savedNetwork.name[0]) beginStation(savedNetwork, false);
        else if (!accessRunning) startAccessPoint();
        frameRequested = true;
    } else if (stationReady && connected && WiFi.localIP() != previousAddress) {
        previousAddress = WiFi.localIP();
        frameRequested = true;
    }

    if (stationReady && accessRunning && now - stationStable >= accessGrace) {
        if (WiFi.mode(WIFI_STA)) {
            dns.stop();
            accessRunning = false;
            Serial.println("[WiFi] Setup AP closed");
        } else {
            stationStable = now;
        }
    }

    if (!stationReady && !stationTrying && !accessRunning && now - lastDnsAttempt >= 5000) {
        startAccessPoint();
    }
    bool hasClients = accessRunning && WiFi.softAPgetStationNum() > 0;
    if (hasClients != accessHasClients) {
        accessHasClients = hasClients;
        if (!hasClients && accessDashboardSeen) {
            accessDashboardSeen = false;
            if (!stationReady) frameRequested = true;
        }
        Serial.printf("[WiFi] Setup AP %s\n", hasClients ? "client joined" : "no clients");
    }
    if (accessRunning && !stationReady && !stationTrying && !listScanning && savedNetwork.name[0]
        && !accessHasClients && now - lastNetworkAttempt >= networkRetry) {
        beginStation(savedNetwork, true);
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

bool freshMeasurement(uint32_t now) {
    return co2 && now - lastSample < 30000;
}

uint64_t uptimeMs() {
    return static_cast<uint64_t>(esp_timer_get_time()) / 1000;
}

uint8_t co2Forecast(uint16_t ppm) {
    if (!ppm || ppm >= settings.threshold) return 0;
    uint16_t recent[8];
    const uint32_t now = history.now();
    if (now <= 8 || now - 8 < firstForecastMinute) return 0;
    for (uint8_t i = 0; i < 8; ++i) {
        const auto *point = history.at(now - 8 + i);
        if (!point) return 0;
        recent[i] = point->average[History::CO2];
    }
    return minutesToCo2Threshold(recent, ppm, settings.threshold);
}

void pollCalibration() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const uint32_t now = millis();
    if ((calibration == Calibration::Preparing || calibration == Calibration::Queued)
        && (!sensorReady || !freshMeasurement(now))) calibration = Calibration::Failed;
    const bool run = calibration == Calibration::Queued;
    const uint16_t reference = calibrationTarget;
    if (run) {
        calibration = Calibration::Running;
        co2 = 0;
        exceedance.reset();
        firstForecastMinute = history.now() + 1;
    }
    xSemaphoreGive(stateMutex);
    if (!run) return;

    // The Sensirion driver waits 500 ms after stop and 400 ms after FRC.
    uint16_t correction = 0xffff;
    int16_t result = sensor.stopPeriodicMeasurement();
    if (!result) result = sensor.performForcedRecalibration(reference, correction);
    const int16_t restart = sensor.startPeriodicMeasurement();
    sensorReady = restart == 0;
    lastSensorAttempt = millis();
    sensorErrors = 0;
    const bool applied = result == 0 && correction != 0xffff;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    calibrationCorrection = applied ? static_cast<int32_t>(correction) - 0x8000 : 0;
    calibration = !applied ? Calibration::Failed : restart ? Calibration::RestartFailed : Calibration::Done;
    frameRequested = true;
    xSemaphoreGive(stateMutex);
    Serial.printf("[SCD41] FRC reference=%u applied=%u correction=%d restart=%d error=%d\n",
                  reference, applied, calibrationCorrection, restart, result);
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
            xSemaphoreTake(stateMutex, portMAX_DELAY);
            if (calibration == Calibration::Preparing) calibration = Calibration::Failed;
            xSemaphoreGive(stateMutex);
        }
        Serial.printf("[SCD41] I2C error %d\n", result);
        return;
    }
    sensorErrors = 0;
    if (!ready || !ppm || !isfinite(t) || !isfinite(rh)) return;

    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const bool fresh = freshMeasurement(now);
    if (co2 && !fresh) firstForecastMinute = history.now() + 1;
    const Co2Level previous = co2Level(fresh ? co2 : 0,
                                        settings.watchThreshold, settings.threshold);
    const Co2Level level = co2Level(ppm, settings.watchThreshold, settings.threshold);
    exceedance.sample(level, uptimeMs());
    co2 = ppm;
    rawTemperature = t;
    const float adjusted = t + settings.temperatureOffset / 100.f;
    temperature = adjusted;
    humidity = rh;
    lastSample = now;
    history.add(ppm, adjusted, rh);
    if (previous != level) frameRequested = true;
    xSemaphoreGive(stateMutex);
    Serial.printf("[SCD41] %u ppm | %.1f C | %.1f %%\n", ppm, adjusted, rh);
}

void refreshDisplay() {
    if (!displayReady) return;
    uint32_t now = millis();
    if (returnFromTest && static_cast<int32_t>(now - returnFromTest) < 0 && !colorTestRequested) return;
    if (forceQrUntil && static_cast<int32_t>(now - forceQrUntil) >= 0) {
        forceQrUntil = 0;
        frameRequested = true;
    }
    uint32_t interval = static_cast<uint32_t>(settings.interval) * 60000;
    if (!frameRequested && !returnFromTest && now - lastFrame < interval) return;
    if (lastFrame && now - lastFrame < minimumFrameGap && !colorTestRequested) return;

    // Give the first SCD41 sample a short window before starting a full E-paper refresh.
    if (!co2 && now < 10000 && !colorTestRequested) return;
    frame = {};
    frame.mode = networkMode();
    currentIp().toString().toCharArray(frame.ip, sizeof(frame.ip));
    if (frame.mode == NetworkMode::Waiting) frame.ip[0] = '\0';
    frame.setupHint = frame.mode == NetworkMode::AccessPoint && (forceQrUntil || !accessDashboardSeen);
    frame.colorTest = colorTestRequested;
    frame.layout = settings.layout;
    frame.custom = settings.custom;
    frame.threshold = settings.threshold;
    frame.co2 = freshMeasurement(now) ? co2 : 0;
    frame.level = co2Level(frame.co2, settings.watchThreshold, settings.threshold);
    frame.forecastMinutes = co2Forecast(frame.co2);
    frame.aboveMinutes = min<uint32_t>(9999, exceedance.seconds(uptimeMs()) / 60);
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

void pollNetworkList() {
    if (!listScanning) return;
    int16_t count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return;
    listScanning = false;
    String items = "[";
    String seen[24];
    uint8_t used = 0;
    for (int16_t i = 0; i < count && i < 255 && used < 24; ++i) {
        String name = WiFi.SSID(i);
        if (name.isEmpty() || name == accessName) continue;
        uint8_t previous = 0;
        while (previous < used && name != seen[previous]) ++previous;
        if (previous < used) continue;
        if (used) items += ',';
        seen[used++] = name;
        items += "{\"ssid\":" + jsonQuote(name) + ",\"rssi\":" + String(WiFi.RSSI(i))
               + ",\"channel\":" + String(WiFi.channel(i)) + "}";
    }
    networkList = items + ']';
    WiFi.scanDelete();
    Serial.printf("[WiFi] Local scan found %u unique networks\n", used);
}

void sendJson(int code, const String &content) {
    server.sendHeader("Cache-Control", "no-store");
    server.send(code, "application/json; charset=utf-8", content);
}

void sendNetworkList() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    String json = String("{\"scanning\":") + (listScanning ? "true" : "false")
                + ",\"networks\":" + networkList + "}";
    xSemaphoreGive(stateMutex);
    sendJson(200, json);
}

void sendState() {
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    if (accessRunning && !accessDashboardSeen && server.client().localIP() == accessAddress) {
        accessDashboardSeen = true;
        if (!stationReady) frameRequested = true;
        Serial.println("[WiFi] Setup client opened dashboard");
    }
    NetworkMode mode = networkMode();
    StateSnapshot state{settings, mode, stationTrying || candidateReceived, history.persistent(),
        freshMeasurement(millis()), mdnsRunning, pendingStored,
        stationReady && stationSaved, temperature, humidity, co2,
        co2 ? (millis() - lastSample) / 1000 : 0, currentIp().toString(),
        mode == NetworkMode::Station ? WiFi.SSID() : String(accessName), networkMessage};
    const MqttSettings broker = mqttSettings;
    const uint32_t aboveSeconds = exceedance.seconds(uptimeMs());
    const uint8_t forecast = co2Forecast(state.hasMeasurement ? state.co2 : 0);
    const Calibration calibrationPhase = calibration;
    const uint32_t preparingMs = millis() - calibrationStarted;
    const uint16_t remaining = calibrationPhase == Calibration::Preparing && preparingMs < calibrationWait
        ? (calibrationWait - preparingMs + 999) / 1000 : 0;
    const int16_t correction = calibrationCorrection;
    xSemaphoreGive(stateMutex);

    String json;
    json.reserve(720);
    json += "{\"mode\":";
    json += jsonQuote(state.mode == NetworkMode::Station ? "station" :
                      state.mode == NetworkMode::AccessPoint ? "ap" : "waiting");
    json += ",\"ip\":" + jsonQuote(state.ip) + ",\"ssid\":" + jsonQuote(state.ssid)
          + ",\"message\":" + jsonQuote(state.message) + ",\"token\":" + jsonQuote(formToken);
    json += String(",\"connecting\":") + (state.trying ? "true" : "false");
    json += String(",\"mdns\":") + (state.mdns ? "true" : "false");
    json += String(",\"persistent\":") + (state.storage ? "true" : "false");
    json += String(",\"pending\":") + (state.pending ? "true" : "false");
    json += String(",\"networkSaved\":") + (state.networkSaved ? "true" : "false");
    json += ",\"threshold\":" + String(state.settings.threshold)
          + ",\"interval\":" + String(state.settings.interval)
          + ",\"layout\":" + String(state.settings.layout)
          + ",\"age\":" + String(state.ageSeconds);
    json += ",\"watchThreshold\":" + String(state.settings.watchThreshold)
          + ",\"aboveSeconds\":" + String(aboveSeconds)
          + ",\"temperatureOffset\":" + String(state.settings.temperatureOffset / 100.f, 2)
          + ",\"calibration\":" + String(static_cast<uint8_t>(calibrationPhase))
          + ",\"calibrationWait\":" + String(remaining)
          + ",\"calibrationCorrection\":" + String(correction);
    json += ",\"forecastMinutes\":" + String(forecast)
          + ",\"customMain\":" + String(static_cast<uint8_t>(state.settings.custom.main))
          + ",\"customLeft\":" + String(static_cast<uint8_t>(state.settings.custom.left))
          + ",\"customRight\":" + String(static_cast<uint8_t>(state.settings.custom.right))
          + ",\"customGraph\":" + String(state.settings.custom.graph);
    if (state.hasMeasurement) {
        json += ",\"sample\":{\"co2\":" + String(state.co2)
             + ",\"temperature\":" + String(state.temperature, 2)
             + ",\"humidity\":" + String(state.humidity, 2) + "}";
    } else json += ",\"sample\":null";
    json += String(",\"mqtt\":{\"enabled\":") + (broker.enabled ? "true" : "false")
         + ",\"host\":" + jsonQuote(broker.host) + ",\"port\":" + String(broker.port)
         + ",\"topic\":" + jsonQuote(broker.topic) + ",\"username\":" + jsonQuote(broker.username)
         + ",\"hasPassword\":" + (broker.password[0] ? "true" : "false")
         + ",\"status\":" + jsonQuote(!broker.enabled ? "disabled" :
                                           state.mode != NetworkMode::Station ? "wifi" : mqtt.status()) + "}";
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

void startNetworkList() {
    if (!authorizePost()) return;
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    bool busy = stationTrying || candidateReceived || candidatePending;
    bool scanning = listScanning;
    if (!busy && !scanning) {
        listScanning = scanning = WiFi.scanNetworks(true, false, false, 200) == WIFI_SCAN_RUNNING;
        if (scanning) networkList = "[]";
    }
    xSemaphoreGive(stateMutex);
    if (busy) sendJson(409, "{\"error\":\"Сначала дождись завершения подключения.\"}");
    else if (!scanning) sendJson(503, "{\"error\":\"Не удалось начать поиск сетей.\"}");
    else sendJson(202, "{\"ok\":true}");
}

void saveScreen() {
    if (!authorizePost()) return;
    const long threshold = server.arg("threshold").toInt();
    const String watchText = server.arg("watchThreshold");
    const long watch = watchText.isEmpty() ? min(800L, threshold - 1) : watchText.toInt();
    const String layout = server.arg("layout");
    const String interval = server.arg("interval");
    if (threshold < 400 || threshold > 6000 || watch < 300 || watch >= threshold
        || (layout != "0" && layout != "1" && layout != "2" && layout != "3")
        || (interval != "3" && interval != "5" && interval != "10" && interval != "15")) {
        sendJson(400, "{\"error\":\"Первый порог должен быть ниже порога проветривания. Проверь настройки экрана.\"}");
        return;
    }
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    Settings proposed{static_cast<uint16_t>(threshold), static_cast<uint8_t>(interval.toInt()),
                      static_cast<uint8_t>(layout.toInt()), static_cast<uint16_t>(watch),
                      settings.temperatureOffset, settings.custom};
    if (server.hasArg("customMain") || proposed.layout == 3) {
        const auto metric = [](const String &value) {
            return value.length() == 1 && value[0] >= '0' && value[0] <= '3'
                ? static_cast<ScreenMetric>(value[0] - '0') : static_cast<ScreenMetric>(255);
        };
        const String graph = server.arg("customGraph");
        proposed.custom = {metric(server.arg("customMain")), metric(server.arg("customLeft")),
                           metric(server.arg("customRight")), static_cast<uint8_t>(graph == "1")};
        if ((graph != "0" && graph != "1") || !proposed.custom.valid()) {
            xSemaphoreGive(stateMutex);
            sendJson(400, "{\"error\":\"Проверь настройки своего экрана.\"}");
            return;
        }
    }
    const bool written = settingsReady
        && preferences.putBytes("screen-v3", &proposed, sizeof(proposed)) == sizeof(proposed);
    if (written) {
        if (settings.threshold != proposed.threshold) {
            exceedance.reset();
            if (freshMeasurement(millis())) {
                exceedance.sample(co2Level(co2, proposed.watchThreshold, proposed.threshold), uptimeMs());
            }
        }
        settings = proposed;
        forceQrUntil = 0;
        frameRequested = true;
    }
    xSemaphoreGive(stateMutex);
    if (!written) {
        sendJson(500, "{\"error\":\"Не удалось сохранить настройки.\"}");
        return;
    }
    sendJson(200, "{\"ok\":true}");
}

void saveTemperatureOffset() {
    if (!authorizePost()) return;
    const String value = server.arg("offset");
    char *end = nullptr;
    const float offset = strtof(value.c_str(), &end);
    if (end == value.c_str() || end != value.c_str() + value.length()
        || !isfinite(offset) || offset < -10 || offset > 10) {
        sendJson(400, "{\"error\":\"Укажи поправку от −10 до +10 °C.\"}");
        return;
    }
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    Settings proposed = settings;
    proposed.temperatureOffset = lroundf(offset * 100);
    const bool written = settingsReady
        && preferences.putBytes("screen-v3", &proposed, sizeof(proposed)) == sizeof(proposed);
    if (written) {
        settings = proposed;
        if (co2) temperature = rawTemperature + settings.temperatureOffset / 100.f;
        frameRequested = true;
    }
    xSemaphoreGive(stateMutex);
    if (written) sendJson(200, "{\"ok\":true}");
    else sendJson(500, "{\"error\":\"Не удалось сохранить поправку.\"}");
}

void configureCalibration() {
    if (!authorizePost()) return;
    const String action = server.arg("action");
    const String referenceText = server.arg("reference");
    const long reference = referenceText.toInt();
    if (action != "prepare" && (action != "apply" || server.arg("confirm") != "1"
        || reference < 400 || reference > 5000 || referenceText != String(reference))) {
        sendJson(400, "{\"error\":\"Укажи измеренное эталонное значение 400–5000 ppm и подтверди.\"}");
        return;
    }
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    const uint32_t now = millis();
    bool accepted = sensorReady && freshMeasurement(now)
        && calibration != Calibration::Queued && calibration != Calibration::Running;
    if (accepted && action == "prepare") {
        calibration = Calibration::Preparing;
        calibrationStarted = now;
    } else {
        accepted = accepted && calibration == Calibration::Preparing && now - calibrationStarted >= calibrationWait;
        if (accepted) {
            calibrationTarget = static_cast<uint16_t>(reference);
            calibration = Calibration::Queued;
        }
    }
    xSemaphoreGive(stateMutex);
    if (accepted) sendJson(202, "{\"ok\":true}");
    else sendJson(409, "{\"error\":\"Для калибровки нужны свежие показания и завершённая подготовка.\"}");
}

void saveMqtt() {
    if (!authorizePost()) return;
    String host = server.arg("host");
    String topic = server.arg("topic");
    const String portText = server.arg("port");
    const String username = server.arg("username");
    const String password = server.arg("password");
    host.trim();
    topic.trim();
    const long port = portText.toInt();
    const bool enabled = server.arg("enabled") == "1";
    const bool clearPassword = server.arg("clearPassword") == "1";
    MqttSettings proposed{};
    const auto validValue = [](const String &value, size_t capacity) {
        return value.length() < capacity && !memchr(value.c_str(), 0, value.length());
    };
    bool valid = validValue(host, sizeof(proposed.host)) && (!enabled || host.length())
        && validValue(topic, sizeof(proposed.topic)) && topic.length() && !topic.endsWith("/")
        && validValue(username, sizeof(proposed.username)) && validValue(password, sizeof(proposed.password))
        && (username.length() || !password.length())
        && portText.length() <= 5 && portText == String(port) && port >= 1 && port <= 65535;
    for (char c : host) valid &= isAscii(c) && (isalnum(c) || c == '.' || c == '-');
    for (unsigned char c : topic) valid &= c >= 33 && c <= 126 && c != '+' && c != '#';
    if (!valid) {
        sendJson(400, "{\"error\":\"Проверь адрес, порт, префикс тем и учётные данные MQTT.\"}");
        return;
    }
    proposed.enabled = enabled;
    proposed.port = static_cast<uint16_t>(port);
    host.toCharArray(proposed.host, sizeof(proposed.host));
    topic.toCharArray(proposed.topic, sizeof(proposed.topic));
    username.toCharArray(proposed.username, sizeof(proposed.username));
    password.toCharArray(proposed.password, sizeof(proposed.password));
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    if (!clearPassword && password.isEmpty() && proposed.port == mqttSettings.port
        && !strcmp(proposed.host, mqttSettings.host) && !strcmp(proposed.username, mqttSettings.username)) {
        strcpy(proposed.password, mqttSettings.password);
    }
    MqttSettings check{};
    const bool written = settingsReady
        && preferences.putBytes("mqtt-v1", &proposed, sizeof(proposed)) == sizeof(proposed)
        && readMqttSettings(check) && memcmp(&proposed, &check, sizeof(proposed)) == 0;
    if (written) {
        mqttSettings = proposed;
        ++mqttRevision;
    }
    xSemaphoreGive(stateMutex);
    if (!written) {
        sendJson(500, "{\"error\":\"Не удалось сохранить настройки MQTT.\"}");
        return;
    }
    sendJson(200, "{\"ok\":true}");
}

void runMqttTask(void *) {
    for (;;) {
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        const MqttSettings config = mqttSettings;
        const uint32_t revision = mqttRevision;
        const bool wifi = stationReady;
        const MqttSample sample{co2, temperature, humidity, freshMeasurement(millis())};
        xSemaphoreGive(stateMutex);
        mqtt.update(config, revision, wifi, sample);
        delay(500);
    }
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
    NetworkConfig proposed{};
    ssid.toCharArray(proposed.name, sizeof(proposed.name));
    password.toCharArray(proposed.password, sizeof(proposed.password));
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    bool busy = candidateReceived || candidatePending || listScanning;
    bool written = !busy && storeNetwork("wifi-pending", proposed);
    if (written) {
        candidate = proposed;
        pendingStored = true;
        candidateReceived = true;
        networkMessage = "";
        Serial.println("[NVS] Pending Wi-Fi saved and read back");
    }
    xSemaphoreGive(stateMutex);
    if (busy) {
        sendJson(409, "{\"error\":\"Поиск или подключение уже идёт. Дождись результата.\"}");
        return;
    }
    if (!written) {
        sendJson(500, "{\"error\":\"Не удалось записать настройки Wi-Fi в память ESP32.\"}");
        return;
    }
    sendJson(202, "{\"ok\":true}");
}

void serveDashboard() {
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", reinterpret_cast<const char *>(WEB_UI), sizeof(WEB_UI));
}

void runWebTask(void *) {
    server.on("/", HTTP_GET, serveDashboard);
    server.on("/api/state", HTTP_GET, sendState);
    server.on("/api/history", HTTP_GET, sendHistory);
    server.on("/api/networks", HTTP_GET, sendNetworkList);
    server.on("/api/networks", HTTP_POST, startNetworkList);
    server.on("/api/screen", HTTP_POST, saveScreen);
    server.on("/api/network", HTTP_POST, acceptNetwork);
    server.on("/api/mqtt", HTTP_POST, saveMqtt);
    server.on("/api/temperature-offset", HTTP_POST, saveTemperatureOffset);
    server.on("/api/calibration", HTTP_POST, configureCalibration);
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
    WiFi.setHostname("air41");
    WiFi.setAutoReconnect(false);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.onEvent(stationEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(stationEvent, ARDUINO_EVENT_WIFI_STA_CONNECTED);
    if (savedNetwork.name[0]) {
        beginStation(savedNetwork, true);
    } else if (pendingStored) {
        candidatePending = true;
        beginStation(candidate, true);
    } else startAccessPoint();
    displayReady = display.begin();
    if (!displayReady) Serial.println("[EPD] Could not create display task");
    if (xTaskCreate(runWebTask, "air41-http", 10240, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("[HTTP] Could not create web task");
    }
    if (xTaskCreate(runMqttTask, "air41-mqtt", 4096, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("[MQTT] Could not create telemetry task");
    }
}

void loop() {
    if (!stateMutex) {
        delay(1000);
        return;
    }
    int command = Serial.read();
    xSemaphoreTake(stateMutex, portMAX_DELAY);
    if (command == 't') {
        colorTestRequested = true;
        frameRequested = true;
    } else if (command == 'a' && accessRunning) {
        reportAccessPoint();
    } else if (command == 'q' && accessRunning && !stationReady) {
        forceQrUntil = millis() + 120000;
        frameRequested = true;
    }
    pollNetwork();
    pollNetworkList();
    if (accessRunning) dns.processNextRequest();
    history.tick();
    refreshDisplay();
    xSemaphoreGive(stateMutex);
    pollCalibration();
    pollSensor();
    delay(15);
}
