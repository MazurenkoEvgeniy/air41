#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_partition.h>
#include <esp_timer.h>

class History {
public:
    static constexpr uint16_t capacity = 1440;
    enum Metric : uint8_t { CO2, Temperature, Humidity };

    struct Minute {
        uint32_t number;
        int32_t average[3];
        int32_t low[3];
        int32_t high[3];
        uint32_t checksum;
    };

    void begin() {
        mounted = LittleFS.begin(false);
        if (!mounted && partitionIsBlank()) {
            mounted = LittleFS.begin(true);
        }
        uint32_t newest = 0;
        if (mounted) {
            for (uint8_t slot = 0; slot < slots; ++slot) {
                char path[20];
                segmentPath(path, slot);
                File file = LittleFS.open(path, "r");
                Minute record;
                while (file && file.read(reinterpret_cast<uint8_t *>(&record), sizeof(record)) == sizeof(record)) {
                    if (!valid(record) || record.number / minutesPerSegment % slots != slot) {
                        continue;
                    }
                    Minute &stored = records[record.number % capacity];
                    if (stored.number < record.number) {
                        stored = record;
                    }
                    newest = max(newest, record.number);
                }
            }
        }
        // On a reboot the outage duration is unknown. Leave a break in uptime history.
        origin = newest ? newest + 2 : 1;
        Serial.printf("[History] %s; newest saved minute %lu\n",
                      mounted ? "LittleFS ready" : "RAM only", static_cast<unsigned long>(newest));
    }

    uint32_t now() const {
        return origin + static_cast<uint32_t>(esp_timer_get_time() / 60000000LL);
    }

    void tick() {
        if (samples > 0 && current.number != now()) {
            current.checksum = checksum(current);
            records[current.number % capacity] = current;
            if (mounted && !append(current)) {
                Serial.println("[History] Could not save minute");
            }
            samples = 0;
        }
    }

    void add(uint16_t co2, float temperature, float humidity) {
        tick();
        int32_t readings[] = {co2, lroundf(temperature * 100), lroundf(humidity * 100)};
        if (samples == 0) {
            current.number = now();
            for (uint8_t i = 0; i < 3; ++i) {
                totals[i] = 0;
                current.low[i] = current.high[i] = readings[i];
            }
        }
        ++samples;
        for (uint8_t i = 0; i < 3; ++i) {
            totals[i] += readings[i];
            current.average[i] = totals[i] / samples;
            current.low[i] = min(current.low[i], readings[i]);
            current.high[i] = max(current.high[i], readings[i]);
        }
    }

    const Minute *at(uint32_t number) const {
        if (number == 0) {
            return nullptr;
        }
        if (samples && number == current.number) {
            return &current;
        }
        const Minute &record = records[number % capacity];
        return record.number == number ? &record : nullptr;
    }

    bool persistent() const { return mounted; }

private:
    static constexpr uint8_t minutesPerSegment = 60;
    static constexpr uint8_t slots = 25;
    static_assert(sizeof(Minute) == 44, "History record format changed");

    Minute records[capacity] = {};
    Minute current = {};
    int32_t totals[3] = {};
    int16_t samples = 0;
    uint32_t origin = 1;
    bool mounted = false;

    static uint32_t checksum(const Minute &record) {
        const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
        uint32_t hash = 2166136261UL;
        for (size_t i = 0; i < offsetof(Minute, checksum); ++i) {
            hash = (hash ^ bytes[i]) * 16777619UL;
        }
        return hash;
    }

    static bool valid(const Minute &record) {
        return record.number > 0 && checksum(record) == record.checksum;
    }

    static void segmentPath(char (&path)[20], uint16_t slot) {
        snprintf(path, sizeof(path), "/air41-v1-%02u.dat", slot);
    }

    static bool partitionIsBlank() {
        const esp_partition_t *partition = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
        if (!partition) {
            return false;
        }
        uint8_t buffer[256];
        for (size_t offset = 0; offset < partition->size; offset += sizeof(buffer)) {
            if (esp_partition_read(partition, offset, buffer, sizeof(buffer)) != ESP_OK) {
                return false;
            }
            for (uint8_t byte : buffer) {
                if (byte != 0xff) {
                    return false;
                }
            }
        }
        return true;
    }

    bool append(const Minute &record) {
        uint32_t segment = record.number / minutesPerSegment;
        char path[20];
        segmentPath(path, segment % slots);
        File file = LittleFS.open(path, "r+");
        Minute first;
        bool sameSegment = file && file.read(reinterpret_cast<uint8_t *>(&first), sizeof(first)) == sizeof(first)
            && valid(first) && first.number / minutesPerSegment == segment;
        if (!sameSegment) {
            if (file) file.close();
            file = LittleFS.open(path, "w");
        }
        if (!file) {
            return false;
        }
        size_t offset = file.size() / sizeof(Minute) * sizeof(Minute);
        if (!file.seek(offset)) {
            return false;
        }
        bool written = file.write(reinterpret_cast<const uint8_t *>(&record), sizeof(record)) == sizeof(record);
        file.close();
        return written;
    }
};
