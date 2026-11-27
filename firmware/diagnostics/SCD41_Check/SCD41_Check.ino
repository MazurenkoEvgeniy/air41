#include <Wire.h>
#include <SensirionI2cScd4x.h>

constexpr uint8_t SDA_PIN = 8;
constexpr uint8_t SCL_PIN = 9;
constexpr uint32_t I2C_CLOCK = 100000;
constexpr uint32_t I2C_SLOW_CLOCK = 25000;
constexpr unsigned long RETRY_INTERVAL_MS = 5000;

SensirionI2cScd4x sensor;
bool measuring = false;
bool inputTestDone = false;
unsigned long lastAttempt = 0;

void testInputLevels() {
    pinMode(SDA_PIN, INPUT_PULLDOWN);
    pinMode(SCL_PIN, INPUT_PULLDOWN);
    delay(10);
    Serial.printf("[I2C] With internal pulldowns: GPIO8=%d GPIO9=%d\n",
                  digitalRead(SDA_PIN), digitalRead(SCL_PIN));
    pinMode(SDA_PIN, INPUT_PULLUP);
    pinMode(SCL_PIN, INPUT_PULLUP);
    delay(10);
    Serial.printf("[I2C] With internal pullups:   GPIO8=%d GPIO9=%d\n",
                  digitalRead(SDA_PIN), digitalRead(SCL_PIN));
}

bool openSensorBus(uint8_t sda, uint8_t scl, uint32_t clock) {
    if (!Wire.begin(sda, scl, clock)) {
        Serial.printf("[I2C] Could not start bus: SDA=%u SCL=%u\n", sda, scl);
        return false;
    }

    Wire.beginTransmission(SCD41_I2C_ADDR_62);
    uint8_t status = Wire.endTransmission();
    Serial.printf("[I2C] SDA=%u SCL=%u at %lu Hz, probe 0x62: status %u\n",
                  sda, scl, static_cast<unsigned long>(clock), status);
    if (status == 0) {
        return true;
    }

    Wire.end();
    return false;
}

bool startMeasurement() {
    if (!inputTestDone) {
        testInputLevels();
        inputTestDone = true;
    }

    if (!openSensorBus(SDA_PIN, SCL_PIN, I2C_CLOCK) &&
        !openSensorBus(SDA_PIN, SCL_PIN, I2C_SLOW_CLOCK)) {
        // Both lines are open-drain, so the reversed assignment can be probed.
        if (!openSensorBus(SCL_PIN, SDA_PIN, I2C_SLOW_CLOCK)) {
            return false;
        }
        Serial.println("[I2C] Sensor answered with SDA/SCL reversed in software");
    }

    sensor.begin(Wire, SCD41_I2C_ADDR_62);
    sensor.stopPeriodicMeasurement();
    int16_t error = sensor.startPeriodicMeasurement();
    if (error != 0) {
        Serial.printf("[SCD41] Start failed: %d\n", error);
        Wire.end();
        return false;
    }

    Serial.println("[SCD41] Periodic measurement started");
    return true;
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    Serial.println("[AIR 41] SCD41-only test");
    measuring = startMeasurement();
    lastAttempt = millis();
}

void loop() {
    if (!measuring) {
        if (millis() - lastAttempt >= RETRY_INTERVAL_MS) {
            measuring = startMeasurement();
            lastAttempt = millis();
        }
        delay(250);
        return;
    }

    bool ready = false;
    int16_t error = sensor.getDataReadyStatus(ready);
    if (error != 0) {
        Serial.printf("[SCD41] Data-ready check failed: %d\n", error);
        Wire.end();
        measuring = false;
        lastAttempt = millis();
        return;
    }

    if (ready) {
        uint16_t co2 = 0;
        float temperature = 0;
        float humidity = 0;
        error = sensor.readMeasurement(co2, temperature, humidity);
        if (error == 0 && co2 != 0) {
            Serial.printf("CO2: %u ppm | Temp: %.1f C | Humidity: %.1f %%\n",
                          co2, temperature, humidity);
        } else {
            Serial.printf("[SCD41] Invalid measurement: error=%d CO2=%u\n", error, co2);
        }
    }
    delay(250);
}
