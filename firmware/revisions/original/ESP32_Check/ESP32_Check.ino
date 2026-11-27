
#include <Wire.h>
#include <SPI.h>
#include <SensirionI2cScd4x.h>
#include <GxEPD2_3C.h>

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
bool firstReading = true;

unsigned long lastDisplay = 0;

uint16_t co2 = 0;
float temperature = 0;
float humidity = 0;

// ===== DISPLAY TEST =====

void testDisplay() {
    Serial.println("[EPD] Testing display...");

    display.setRotation(1);
    display.setFullWindow();

    display.firstPage();
    do {
        display.fillScreen(GxEPD_WHITE);

        display.setTextColor(GxEPD_BLACK);
        display.setTextSize(3);
        display.setCursor(12, 12);
        display.print("AIR 41");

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

    Serial.println("[EPD] Test image sent");
}

// ===== SENSOR INIT =====

bool initSensor() {
    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(100000);

    Wire.beginTransmission(0x62);

    if (Wire.endTransmission() != 0) {
        Serial.println("[ERROR] SCD41 not found!");
        return false;
    }

    Serial.println("[OK] SCD41 found at 0x62");

    scd41.begin(Wire, 0x62);

    // Stop any previous measurement
    scd41.stopPeriodicMeasurement();
    delay(500);

    int16_t error = scd41.startPeriodicMeasurement();

    if (error != 0) {
        Serial.printf("[ERROR] SCD41 start: %d\n", error);
        return false;
    }

    Serial.println("[OK] SCD41 measurement started");

    return true;
}

// ===== MAIN DISPLAY =====

void drawMeasurements() {
    Serial.println("[EPD] Updating measurements...");

    uint16_t co2Color =
        co2 >= 1000 ? GxEPD_RED : GxEPD_BLACK;

    display.setFullWindow();

    display.firstPage();
    do {
        display.fillScreen(GxEPD_WHITE);

        // Header
        display.setTextColor(GxEPD_BLACK);
        display.setTextSize(1);

        display.setCursor(8, 5);
        display.print("AIR 41");

        display.setCursor(222, 5);
        display.print("LIVE DATA");

        display.drawFastHLine(
            8, 17, 280, GxEPD_BLACK
        );

        // CO2
        display.setCursor(8, 24);
        display.setTextSize(2);
        display.print("CO2");

        display.setTextColor(co2Color);
        display.setTextSize(co2 >= 10000 ? 4 : 5);

        display.setCursor(5, 48);
        display.print(co2);

        display.setTextSize(1);
        display.setCursor(145, 77);
        display.print("ppm");

        // Air status
        display.fillRect(8, 95, 164, 22, co2Color);

        display.setTextColor(GxEPD_WHITE);
        display.setTextSize(1);
        display.setCursor(16, 103);

        if (co2 < 800) {
            display.print("GOOD AIR");
        } else if (co2 < 1000) {
            display.print("ACCEPTABLE");
        } else if (co2 < 1500) {
            display.print("VENTILATE ROOM");
        } else {
            display.print("HIGH CO2!");
        }

        // Separator
        display.setTextColor(GxEPD_BLACK);

        display.drawFastVLine(
            181, 23, 97, GxEPD_BLACK
        );

        // Temperature
        display.setTextSize(1);
        display.setCursor(192, 25);
        display.print("TEMPERATURE");

        display.setTextSize(2);
        display.setCursor(192, 42);
        display.print(temperature, 1);
        display.print(" C");

        display.drawFastHLine(
            192, 68, 96, GxEPD_BLACK
        );

        // Humidity
        display.setTextSize(1);
        display.setCursor(192, 79);
        display.print("HUMIDITY");

        display.setTextSize(3);
        display.setCursor(192, 96);
        display.print(humidity, 0);
        display.print("%");

    } while (display.nextPage());

    display.powerOff();

    Serial.println("[EPD] Update finished");
}

// ===== SETUP =====

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println();
    Serial.println("======================");
    Serial.println(" AIR 41 HARDWARE TEST ");
    Serial.println("======================");

    sensorOK = initSensor();

    SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);

    display.epd2.selectSPI(
        SPI,
        SPISettings(4000000, MSBFIRST, SPI_MODE0)
    );

    display.init(115200, true, 2, false);

    testDisplay();

    if (!sensorOK) {
        Serial.println("Check SCD41 wiring!");
        return;
    }

    Serial.println("Waiting for sensor data...");
}

// ===== LOOP =====

void loop() {
    if (!sensorOK) {
        delay(2000);
        return;
    }

    bool dataReady = false;

    int16_t error = scd41.getDataReadyStatus(dataReady);

    if (error != 0) {
        Serial.printf("[ERROR] Data ready: %d\n", error);
        delay(1000);
        return;
    }

    if (!dataReady) {
        delay(250);
        return;
    }

    error = scd41.readMeasurement(
        co2,
        temperature,
        humidity
    );

    if (error != 0 || co2 == 0) {
        Serial.printf("[ERROR] Invalid data: %d\n", error);
        delay(1000);
        return;
    }

    Serial.printf(
        "CO2: %u ppm | Temp: %.1f C | Humidity: %.1f %%\n",
        co2,
        temperature,
        humidity
    );

    if (firstReading ||
        millis() - lastDisplay >= DISPLAY_INTERVAL) {

        drawMeasurements();

        firstReading = false;
        lastDisplay = millis();
    }

    delay(250);
}
