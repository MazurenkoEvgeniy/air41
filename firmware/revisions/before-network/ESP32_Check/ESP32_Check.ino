#include <Wire.h>
#include <SPI.h>
#include <SensirionI2cScd4x.h>
#include <GxEPD2_3C.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

// ===== SCD41 =====
#define I2C_SDA 8
#define I2C_SCL 9

// ===== E-PAPER =====
#define EPD_CS   10
#define EPD_MOSI 11
#define EPD_SCK  12
#define EPD_DC   13
#define EPD_RST  14
#define EPD_BUSY 21

#define DISPLAY_INTERVAL 180000UL
#define DISPLAY_TEST_INTERVAL 15000UL

constexpr uint16_t CO2_THRESHOLD = 1000;
constexpr uint16_t HISTORY_MINUTES = 360;

struct Co2Minute {
    uint32_t minute;
    uint16_t ppm;
};

Co2Minute co2History[HISTORY_MINUTES] = {};
uint32_t latestSampleMinute = 0;
uint32_t minuteTotal = 0;
uint16_t minuteSamples = 0;

SensirionI2cScd4x scd41;

GxEPD2_3C<GxEPD2_290_C90c,
          GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(
        EPD_CS,
        EPD_DC,
        EPD_RST,
        EPD_BUSY
    )
);

bool sensorOK = false;
bool dashboardShown = false;
bool colorTestVisible = false;
bool i2cReady = false;
bool displayBusySeen = false;

unsigned long lastDisplay = 0;
unsigned long lastSensorAttempt = 0;
unsigned long lastSensorPoll = 0;
unsigned long sensorPollInterval = 250;

uint16_t co2 = 0;
float temperature = 0;
float humidity = 0;

// Seven-pixel bitmap labels keep Cyrillic text legible at the native resolution.
const uint8_t SubscriptTwo[] PROGMEM = {0, 0, 0, 0x60, 0x10, 0x20, 0x70};
constexpr int16_t VentilateWidth = 59;
const uint8_t VentilateLabel[] PROGMEM = {  // ПРОВЕТРИТЬ
    0xfb, 0xc7, 0x3c, 0xfb, 0xef, 0x22, 0xfa, 0x00,
    0x8a, 0x28, 0xa2, 0x80, 0x88, 0xa2, 0x22, 0x00,
    0x8a, 0x28, 0xa2, 0x80, 0x88, 0xa6, 0x22, 0x00,
    0x8b, 0xc8, 0xbc, 0xf0, 0x8f, 0x2a, 0x23, 0xc0,
    0x8a, 0x08, 0xa2, 0x80, 0x88, 0x32, 0x22, 0x20,
    0x8a, 0x08, 0xa2, 0x80, 0x88, 0x22, 0x22, 0x20,
    0x8a, 0x07, 0x3c, 0xf8, 0x88, 0x22, 0x23, 0xc0,
};

constexpr int16_t NormalWidth = 41;
const uint8_t NormalLabel[] PROGMEM = {  // В НОРМЕ
    0xf0, 0x08, 0x9c, 0xf2, 0x2f, 0x80,
    0x88, 0x08, 0xa2, 0x8b, 0x68, 0x00,
    0x88, 0x08, 0xa2, 0x8a, 0xa8, 0x00,
    0xf0, 0x0f, 0xa2, 0xf2, 0xaf, 0x00,
    0x88, 0x08, 0xa2, 0x82, 0x28, 0x00,
    0x88, 0x08, 0xa2, 0x82, 0x28, 0x00,
    0xf0, 0x08, 0x9c, 0x82, 0x2f, 0x80,
};

constexpr int16_t TemperatureWidth = 29;
const uint8_t TemperatureLabel[] PROGMEM = {  // ТЕМП.
    0xfb, 0xe8, 0xbe, 0x00,
    0x22, 0x0d, 0xa2, 0x00,
    0x22, 0x0a, 0xa2, 0x00,
    0x23, 0xca, 0xa2, 0x00,
    0x22, 0x08, 0xa2, 0x00,
    0x22, 0x08, 0xa2, 0x00,
    0x23, 0xe8, 0xa2, 0x20,
};

constexpr int16_t HumidityWidth = 35;
const uint8_t HumidityLabel[] PROGMEM = {  // ВЛАЖН.
    0xf0, 0xe7, 0x2a, 0x88, 0x00,
    0x89, 0x28, 0xaa, 0x88, 0x00,
    0x89, 0x28, 0x9c, 0x88, 0x00,
    0xf1, 0x2f, 0x88, 0xf8, 0x00,
    0x89, 0x28, 0x9c, 0x88, 0x00,
    0x89, 0x28, 0xaa, 0x88, 0x00,
    0xf2, 0x28, 0xaa, 0x88, 0x80,
};

constexpr int16_t HistoryWidth = 83;
const uint8_t HistoryLabel[] PROGMEM = {  // СО₂ ЗА 6 ЧАСОВ
    0x71, 0xc0, 0x00, 0x71, 0xc0, 0x1c, 0x02, 0x27, 0x1c, 0x73, 0xc0,
    0x8a, 0x20, 0x00, 0x8a, 0x20, 0x20, 0x02, 0x28, 0xa2, 0x8a, 0x20,
    0x82, 0x20, 0x00, 0x0a, 0x20, 0x20, 0x02, 0x28, 0xa0, 0x8a, 0x20,
    0x82, 0x26, 0x00, 0x33, 0xe0, 0x3c, 0x01, 0xef, 0xa0, 0x8b, 0xc0,
    0x82, 0x21, 0x00, 0x0a, 0x20, 0x22, 0x00, 0x28, 0xa0, 0x8a, 0x20,
    0x8a, 0x22, 0x00, 0x8a, 0x20, 0x22, 0x00, 0x28, 0xa2, 0x8a, 0x20,
    0x71, 0xc7, 0x00, 0x72, 0x20, 0x1c, 0x00, 0x28, 0x9c, 0x73, 0xc0,
};

constexpr int16_t PastWidth = 23;
const uint8_t PastLabel[] PROGMEM = {  // −6 Ч
    0x01, 0xc0, 0x22,
    0x02, 0x00, 0x22,
    0x02, 0x00, 0x22,
    0xfb, 0xc0, 0x1e,
    0x02, 0x20, 0x02,
    0x02, 0x20, 0x02,
    0x01, 0xc0, 0x02,
};

constexpr int16_t NowWidth = 35;
const uint8_t NowLabel[] PROGMEM = {  // СЕЙЧАС
    0x73, 0xe5, 0x22, 0x71, 0xc0,
    0x8a, 0x02, 0x22, 0x8a, 0x20,
    0x82, 0x08, 0xa2, 0x8a, 0x00,
    0x83, 0xc9, 0x9e, 0xfa, 0x00,
    0x82, 0x0a, 0x82, 0x8a, 0x00,
    0x8a, 0x0c, 0x82, 0x8a, 0x20,
    0x73, 0xe8, 0x82, 0x89, 0xc0,
};

// ===== DISPLAY TEST =====

void readSensorIfReady();

void recordDisplayBusy(const void*) {
    displayBusySeen = true;
    readSensorIfReady();
    delay(1);
}

void testDisplay() {
    Serial.println("[EPD] Testing display...");
    displayBusySeen = false;

    display.setFont();
    display.setFullWindow();

    display.firstPage();
    do {
        display.fillScreen(GxEPD_WHITE);

        display.setTextColor(GxEPD_BLACK);
        display.setTextSize(3);
        display.setCursor(12, 12);
        display.print("TEST");

        display.setTextSize(1);
        display.setCursor(12, 43);
        display.print("HARDWARE TEST");

        display.fillRect(12, 60, 128, 36, GxEPD_BLACK);
        display.fillRect(156, 60, 128, 36, GxEPD_RED);

        display.setTextColor(GxEPD_WHITE);

        display.setCursor(55, 74);
        display.print("BLACK");

        display.setCursor(205, 74);
        display.print("RED");

        display.setTextColor(GxEPD_BLACK);
        display.setCursor(12, 112);
        display.print("ESP32-S3 + SCD41 + E-PAPER");

    } while (display.nextPage());

    display.powerOff();

    if (displayBusySeen) {
        Serial.println("[EPD] BUSY asserted during test refresh");
    } else {
        Serial.println("[ERROR] E-paper BUSY did not assert during the test refresh");
    }
    colorTestVisible = true;
    lastDisplay = millis();
}

// ===== SENSOR INIT =====

void scanI2C() {
    Serial.printf("[I2C] Idle levels: SDA=%d SCL=%d\n",
                  gpio_get_level(static_cast<gpio_num_t>(I2C_SDA)),
                  gpio_get_level(static_cast<gpio_num_t>(I2C_SCL)));
    bool found = false;
    for (uint8_t address = 0x08; address <= 0x77; ++address) {
        Wire.beginTransmission(address);
        uint8_t result = Wire.endTransmission();
        if (result == 0) {
            Serial.printf("[I2C] ACK at 0x%02X\n", address);
            found = true;
        } else if (result == 5) {
            Serial.printf("[ERROR] I2C timed out at 0x%02X\n", address);
            return;
        }
    }
    if (!found) {
        Serial.println("[I2C] No addresses acknowledged");
    }
}

bool initSensor(bool reportMissing) {
    Wire.beginTransmission(SCD41_I2C_ADDR_62);

    uint8_t result = Wire.endTransmission();
    if (result != 0) {
        if (reportMissing) {
            Serial.printf("[ERROR] SCD41 probe at 0x62 failed: Wire status %u\n", result);
            scanI2C();
        }
        return false;
    }

    Serial.println("[OK] SCD41 found at 0x62");

    scd41.begin(Wire, SCD41_I2C_ADDR_62);

    // The library waits for the sensor after a successful stop.
    scd41.stopPeriodicMeasurement();

    int16_t error = scd41.startPeriodicMeasurement();

    if (error != 0) {
        Serial.printf("[ERROR] SCD41 start: %d\n", error);
        return false;
    }

    Serial.println("[OK] SCD41 measurement started");

    return true;
}

// ===== MAIN DISPLAY =====

void drawHistory(uint32_t nowMinute) {
    constexpr int16_t left = 181;
    constexpr int16_t right = 284;
    constexpr int16_t top = 30;
    constexpr int16_t bottom = 108;

    uint32_t upper = 1600;
    uint16_t lower = 400;
    for (const Co2Minute &point : co2History) {
        if (point.ppm != 0 && nowMinute - point.minute < HISTORY_MINUTES) {
            if (point.ppm > upper) {
                upper = ((static_cast<uint32_t>(point.ppm) + 499) / 500) * 500;
            }
            if (point.ppm < lower) {
                lower = 0;
            }
        }
    }

    const auto ppmY = [upper, lower](uint32_t ppm) {
        return bottom - static_cast<int16_t>(
            (ppm - lower) * (bottom - top) / (upper - lower));
    };

    display.setFont();
    display.setTextSize(1);
    display.setTextColor(GxEPD_BLACK);
    display.drawBitmap(156, 12, HistoryLabel, HistoryWidth, 7, GxEPD_BLACK);
    display.drawFastVLine(left, top, bottom - top + 1, GxEPD_BLACK);
    display.drawFastHLine(left, bottom, right - left + 1, GxEPD_BLACK);

    char upperLabel[6];
    snprintf(upperLabel, sizeof(upperLabel), "%lu", static_cast<unsigned long>(upper));
    display.setCursor(left - 3 - 6 * strlen(upperLabel), top - 3);
    display.print(upperLabel);

    display.setCursor(left - (lower == 0 ? 9 : 21), bottom - 3);
    display.print(lower);

    int16_t thresholdY = ppmY(CO2_THRESHOLD);
    if (thresholdY < bottom - 8) {
        display.setCursor(left - 27, thresholdY - 3);
        display.print(CO2_THRESHOLD);
    }
    for (int16_t x = left + 2; x < right; x += 6) {
        display.drawFastHLine(x, thresholdY, 3, GxEPD_RED);
    }

    int16_t previousX = 0;
    int16_t previousY = 0;
    bool previousMinutePresent = false;
    for (int16_t age = HISTORY_MINUTES - 1; age >= 0; --age) {
        if (static_cast<uint32_t>(age) > nowMinute) {
            continue;
        }
        uint32_t minute = nowMinute - age;
        const Co2Minute &point = co2History[minute % HISTORY_MINUTES];
        if (point.ppm == 0 || point.minute != minute) {
            previousMinutePresent = false;
            continue;
        }
        int16_t x = right - age * (right - left) / (HISTORY_MINUTES - 1);
        int16_t y = ppmY(point.ppm);
        if (previousMinutePresent) {
            display.drawLine(previousX, previousY, x, y, GxEPD_BLACK);
        } else {
            display.drawPixel(x, y, GxEPD_BLACK);
        }
        if (age == 0) {
            display.fillCircle(x, y, 2,
                               point.ppm >= CO2_THRESHOLD ? GxEPD_RED : GxEPD_BLACK);
        }
        previousX = x;
        previousY = y;
        previousMinutePresent = true;
    }

    display.drawBitmap(left, 117, PastLabel, PastWidth, 7, GxEPD_BLACK);
    display.drawBitmap(right - NowWidth + 2, 117, NowLabel, NowWidth, 7, GxEPD_BLACK);
}

void drawMeasurements() {
    Serial.printf("[EPD] Updating dashboard: %u ppm | %.1f C | %.1f %%\n",
                  co2, temperature, humidity);
    displayBusySeen = false;

    const bool aboveThreshold = co2 >= CO2_THRESHOLD;
    const uint16_t co2Color = aboveThreshold ? GxEPD_RED : GxEPD_BLACK;
    uint32_t nowMinute = latestSampleMinute;

    char temperatureText[12];
    snprintf(temperatureText, sizeof(temperatureText), "%.1f", temperature);
    if (char *decimal = strchr(temperatureText, '.')) {
        *decimal = ',';
    }
    char humidityText[12];
    snprintf(humidityText, sizeof(humidityText), "%.1f%%", humidity);
    if (char *decimal = strchr(humidityText, '.')) {
        *decimal = ',';
    }

    display.setFullWindow();
    display.firstPage();
    do {
        display.fillScreen(GxEPD_WHITE);
        display.setFont();
        display.setTextSize(1);
        display.setTextColor(GxEPD_BLACK);
        display.setCursor(10, 11);
        display.print("CO");
        display.drawBitmap(22, 12, SubscriptTwo, 5, 7, GxEPD_BLACK);
        display.setCursor(33, 11);
        display.print("ppm");

        display.setFont(co2 >= 10000 ? &FreeSansBold18pt7b : &FreeSansBold24pt7b);
        display.setTextColor(co2Color);
        display.setCursor(8, 67);
        display.print(co2);

        display.drawBitmap(10, 79,
                           aboveThreshold ? VentilateLabel : NormalLabel,
                           aboveThreshold ? VentilateWidth : NormalWidth, 7, co2Color);
        display.drawFastHLine(10, 94, 127, GxEPD_BLACK);
        display.drawFastVLine(146, 11, 112, GxEPD_BLACK);

        display.drawBitmap(10, 101, TemperatureLabel, TemperatureWidth, 7, GxEPD_BLACK);
        display.drawBitmap(77, 101, HumidityLabel, HumidityWidth, 7, GxEPD_BLACK);
        display.setFont(&FreeSansBold9pt7b);
        display.setTextColor(GxEPD_BLACK);
        display.setCursor(10, 122);
        display.print(temperatureText);
        int16_t degreeX = display.getCursorX() + 3;
        display.drawCircle(degreeX, 113, 2, GxEPD_BLACK);
        display.setCursor(degreeX + 4, 122);
        display.print('C');
        display.setCursor(77, 122);
        display.print(humidityText);

        drawHistory(nowMinute);
    } while (display.nextPage());

    display.powerOff();
    Serial.println(displayBusySeen
        ? "[EPD] Dashboard refresh finished with BUSY response"
        : "[ERROR] E-paper BUSY did not assert during dashboard refresh");
}

void readSensorIfReady() {
    unsigned long now = millis();
    if (!sensorOK || now - lastSensorPoll < sensorPollInterval) {
        return;
    }
    lastSensorPoll = now;

    bool dataReady = false;
    int16_t error = scd41.getDataReadyStatus(dataReady);
    if (error != 0) {
        Serial.printf("[ERROR] Data ready: %d\n", error);
        sensorPollInterval = 1000;
        return;
    }
    sensorPollInterval = 250;
    if (!dataReady) {
        return;
    }

    uint16_t sampleCo2;
    float sampleTemperature;
    float sampleHumidity;
    error = scd41.readMeasurement(sampleCo2, sampleTemperature, sampleHumidity);
    if (error != 0 || sampleCo2 == 0) {
        Serial.printf("[ERROR] Invalid data: %d\n", error);
        return;
    }

    co2 = sampleCo2;
    temperature = sampleTemperature;
    humidity = sampleHumidity;

    // Wall-clock time is unnecessary for a relative six-hour history.
    uint32_t minute = esp_timer_get_time() / 60000000ULL;
    latestSampleMinute = minute;
    Co2Minute &point = co2History[minute % HISTORY_MINUTES];
    if (point.ppm == 0 || point.minute != minute) {
        point.minute = minute;
        minuteTotal = 0;
        minuteSamples = 0;
    }
    minuteTotal += co2;
    ++minuteSamples;
    point.ppm = (minuteTotal + minuteSamples / 2) / minuteSamples;

    Serial.printf("CO2: %u ppm | Temp: %.1f C | Humidity: %.1f %%\n",
                  co2, temperature, humidity);
}

// ===== SETUP =====

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println();
    Serial.println("======================");
    Serial.println(" AIR 41 DASHBOARD ");
    Serial.println("======================");

    i2cReady = Wire.begin(I2C_SDA, I2C_SCL, 100000);
    if (i2cReady) {
        sensorOK = initSensor(true);
    } else {
        Serial.println("[ERROR] Could not initialize the I2C bus");
    }
    lastSensorAttempt = millis();

    SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);

    display.epd2.selectSPI(
        SPI,
        SPISettings(4000000, MSBFIRST, SPI_MODE0)
    );

    // Use the reset pulse from the WeAct ESP32 example.
    display.init(115200, true, 50, false);
    display.epd2.setBusyCallback(recordDisplayBusy);

    display.setRotation(1);
    Serial.println("[EPD] Send t for the color test");

    if (!sensorOK) {
        Serial.println("Check SCD41 wiring!");
        return;
    }

    Serial.println("Waiting for sensor data...");
}

// ===== LOOP =====

void loop() {
    if (Serial.available() && Serial.read() == 't') {
        testDisplay();
    }

    if (!sensorOK && i2cReady && millis() - lastSensorAttempt >= 5000) {
        lastSensorAttempt = millis();
        sensorOK = initSensor(false);
    }

    readSensorIfReady();
    unsigned long elapsed = millis() - lastDisplay;
    bool refreshDue = colorTestVisible ? elapsed >= DISPLAY_TEST_INTERVAL
                                       : !dashboardShown || elapsed >= DISPLAY_INTERVAL;
    if (co2 != 0 && refreshDue) {
        drawMeasurements();
        dashboardShown = true;
        colorTestVisible = false;
        lastDisplay = millis();
    }

    delay(25);
}
