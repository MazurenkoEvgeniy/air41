#pragma once

#include <Arduino.h>
#include <mqtt_client.h>
#include <atomic>

struct MqttSettings {
    uint16_t port = 1883;
    uint8_t enabled = 0;
    char host[128] = {};
    char topic[97] = "air41";
    char username[65] = {};
    char password[129] = {};
};

struct MqttSample {
    uint16_t co2;
    float temperature;
    float humidity;
    bool fresh;
};

class MqttTelemetry {
public:
    const char *status() const { return state.load(); }

    void update(const MqttSettings &settings, uint32_t revision, bool wifi, const MqttSample &sample) {
        if (!settings.enabled || !wifi) {
            stop(wifi);
            nextStart = 0;
            state = settings.enabled ? "wifi" : "disabled";
            return;
        }
        const uint32_t now = millis();
        if (appliedRevision != revision) {
            stop(true);
            appliedRevision = revision;
            nextStart = 0;
        }
        if (!client) {
            if (nextStart && static_cast<int32_t>(now - nextStart) < 0) return;
            nextStart = now + 10000;
            start(settings);
            return;
        }
        if (!connected.load()) return;
        const uint32_t epoch = session.load();
        if (announcedSession != epoch) {
            if (esp_mqtt_client_enqueue(client, availability, "online", 0, 1, true, true) < 0) return;
            announcedSession = epoch;
            hasPublished = false;
        }
        if (!sample.fresh || (hasPublished && now - lastPublish < 30000)) return;
        char message[96];
        snprintf(message, sizeof(message),
                 "{\"co2\":%u,\"temperature\":%.2f,\"humidity\":%.2f}",
                 static_cast<unsigned>(sample.co2), sample.temperature, sample.humidity);
        if (esp_mqtt_client_enqueue(client, topic, message, 0, 1, true, true) >= 0) {
            lastPublish = now;
            hasPublished = true;
        }
    }

private:
    esp_mqtt_client_handle_t client = nullptr;
    std::atomic<const char *> state{"disabled"};
    std::atomic<bool> connected{false};
    std::atomic<uint32_t> session{0};
    uint32_t appliedRevision = 0;
    uint32_t nextStart = 0;
    uint32_t announcedSession = 0;
    uint32_t lastPublish = 0;
    bool hasPublished = false;
    char topic[sizeof(MqttSettings::topic) + sizeof("/state")];
    char availability[sizeof(MqttSettings::topic) + sizeof("/availability")];

    void start(const MqttSettings &settings) {
        snprintf(topic, sizeof(topic), "%s/state", settings.topic);
        snprintf(availability, sizeof(availability), "%s/availability", settings.topic);
        esp_mqtt_client_config_t config{};
        config.broker.address.hostname = settings.host;
        config.broker.address.port = settings.port;
        config.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;
        if (settings.username[0]) config.credentials.username = settings.username;
        if (settings.password[0]) config.credentials.authentication.password = settings.password;
        config.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
        config.session.keepalive = 30;
        config.session.last_will.topic = availability;
        config.session.last_will.msg = "offline";
        config.session.last_will.qos = 1;
        config.session.last_will.retain = true;
        config.network.timeout_ms = 4000;
        config.network.reconnect_timeout_ms = 10000;
        config.outbox.limit = 2048;
        config.buffer.size = 1024;
        state = "connecting";
        client = esp_mqtt_client_init(&config);
        if (client && esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onEvent, this) == ESP_OK
                   && esp_mqtt_client_start(client) == ESP_OK) return;
        if (client) esp_mqtt_client_destroy(client);
        client = nullptr;
        state = "retrying";
    }

    void stop(bool wifi) {
        if (!client) return;
        if (wifi && connected.load()) {
            esp_mqtt_client_publish(client, availability, "offline", 0, 1, true);
        }
        esp_mqtt_client_destroy(client);
        client = nullptr;
        connected = false;
    }

    static void onEvent(void *user, esp_event_base_t, int32_t event, void *data) {
        auto &self = *static_cast<MqttTelemetry *>(user);
        switch (event) {
        case MQTT_EVENT_CONNECTED:
            ++self.session;
            self.connected = true;
            self.state = "connected";
            Serial.println("[MQTT] Connected");
            break;
        case MQTT_EVENT_ERROR: {
            const auto *info = static_cast<esp_mqtt_event_t *>(data)->error_handle;
            const bool refused = info && info->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED;
            self.state = refused ? "rejected" : "retrying";
            if (refused) Serial.printf("[MQTT] Broker refused connection, code %d\n", info->connect_return_code);
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            self.connected = false;
            if (strcmp(self.state.load(), "rejected")) self.state = "retrying";
            break;
        default:
            break;
        }
    }
};
