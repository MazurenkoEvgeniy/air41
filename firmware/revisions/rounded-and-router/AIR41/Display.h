#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_3C.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include "Labels.h"
#include "SetupQR.h"
#include "Co2Digits.h"

enum class NetworkMode : uint8_t { Waiting, Station, AccessPoint };

struct DisplayFrame {
    static constexpr uint16_t historyLength = 360;
    uint16_t history[historyLength];
    char ip[16];
    char ssid[25];
    uint16_t co2;
    uint16_t threshold;
    uint16_t humidity;
    int16_t temperature;
    uint8_t layout;
    NetworkMode mode;
    bool setupHint;
    bool colorTest;
};

class PaperDisplay {
public:
    bool begin() {
        queue = xQueueCreate(1, sizeof(DisplayFrame));
        return queue && xTaskCreate(run, "air41-epaper", 7168, this, 1, nullptr) == pdPASS;
    }

    void show(const DisplayFrame &frame) {
        xQueueOverwrite(queue, &frame);
    }

private:
    GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> paper{GxEPD2_290_C90c(10, 13, 14, 21)};
    QueueHandle_t queue = nullptr;
    bool busySeen = false;

    static void run(void *argument) {
        auto &self = *static_cast<PaperDisplay *>(argument);
        SPI.begin(12, -1, 11, 10);
        self.paper.epd2.selectSPI(SPI, SPISettings(4000000, MSBFIRST, SPI_MODE0));
        self.paper.init(115200, true, 50, false);
        self.paper.setRotation(1);
        self.paper.epd2.setBusyCallback(recordBusy, &self);
        DisplayFrame frame;
        while (true) {
            if (xQueueReceive(self.queue, &frame, portMAX_DELAY) == pdPASS) self.draw(frame);
        }
    }

    static void recordBusy(const void *argument) {
        const_cast<PaperDisplay *>(static_cast<const PaperDisplay *>(argument))->busySeen = true;
        delay(1);
    }

    void textAt(int16_t x, int16_t y, const char *text) {
        paper.setCursor(x, y);
        paper.print(text);
    }

    void drawNetwork(const DisplayFrame &frame) {
        paper.setFont();
        paper.setTextSize(1);
        paper.setTextColor(GxEPD_BLACK);
        if (frame.mode == NetworkMode::Station) {
            paper.fillCircle(10, 7, 2, GxEPD_BLACK);
            textAt(17, 4, "Wi-Fi");
            paper.drawBitmap(51, 4, ConnectedLabel, ConnectedWidth, 7, GxEPD_BLACK);
        } else if (frame.mode == NetworkMode::AccessPoint) {
            paper.drawCircle(10, 7, 2, GxEPD_BLACK);
            paper.drawBitmap(17, 4, AccessPointLabel, AccessPointWidth, 7, GxEPD_BLACK);
        } else {
            paper.drawBitmap(10, 4, ConnectingLabel, ConnectingWidth, 7, GxEPD_BLACK);
        }
        if (frame.setupHint) {
            textAt(10, 19, frame.ip);
            paper.drawFastHLine(8, 15, 137, GxEPD_BLACK);
        } else {
            textAt(286 - 6 * strlen(frame.ip), 4, frame.ip);
            paper.drawFastHLine(8, 15, 280, GxEPD_BLACK);
        }
    }

    void drawHistory(const DisplayFrame &frame) {
        constexpr int16_t left = 181, right = 284, top = 44, bottom = 105;
        uint32_t upper = 1600;
        uint16_t lower = 400;
        for (uint16_t ppm : frame.history) {
            if (ppm > upper) upper = (static_cast<uint32_t>(ppm) + 499) / 500 * 500;
            if (ppm && ppm < lower) lower = 0;
        }
        const auto ppmY = [=](uint32_t ppm) {
            return bottom - static_cast<int16_t>((ppm - lower) * (bottom - top) / (upper - lower));
        };
        paper.setFont();
        paper.setTextColor(GxEPD_BLACK);
        paper.drawBitmap(156, 25, HistoryLabel, HistoryWidth, 7, GxEPD_BLACK);
        paper.drawFastVLine(left, top, bottom - top + 1, GxEPD_BLACK);
        paper.drawFastHLine(left, bottom, right - left + 1, GxEPD_BLACK);
        char label[6];
        snprintf(label, sizeof(label), "%lu", static_cast<unsigned long>(upper));
        textAt(left - 3 - 6 * strlen(label), top - 3, label);
        paper.setCursor(left - (lower ? 21 : 9), bottom - 3);
        paper.print(lower);
        if (frame.threshold < upper) {
            int16_t at = ppmY(frame.threshold);
            if (at > top + 8 && at < bottom - 8) {
                paper.setCursor(left - 3 - (frame.threshold >= 1000 ? 24 : 18), at - 3);
                paper.print(frame.threshold);
            }
            for (int16_t x = left + 2; x + 2 < right; x += 6) {
                paper.drawFastHLine(x, at, 3, GxEPD_RED);
            }
        }
        int16_t previousX = 0, previousY = 0;
        bool havePrevious = false;
        for (uint16_t i = 0; i < DisplayFrame::historyLength; ++i) {
            uint16_t ppm = frame.history[i];
            if (ppm == 0) {
                havePrevious = false;
                continue;
            }
            int16_t x = left + static_cast<uint32_t>(i) * (right - left) / (DisplayFrame::historyLength - 1);
            int16_t y = ppmY(ppm);
            if (havePrevious) paper.drawLine(previousX, previousY, x, y, GxEPD_BLACK);
            else paper.drawPixel(x, y, GxEPD_BLACK);
            if (i + 1 == DisplayFrame::historyLength) {
                paper.fillCircle(x, y, 2, ppm >= frame.threshold ? GxEPD_RED : GxEPD_BLACK);
            }
            previousX = x;
            previousY = y;
            havePrevious = true;
        }
        paper.drawBitmap(left, 114, PastLabel, PastWidth, 7, GxEPD_BLACK);
        paper.drawBitmap(right - NowWidth + 2, 114, NowLabel, NowWidth, 7, GxEPD_BLACK);
    }

    void drawClimateValue(int16_t x, int16_t baseline, const char *value) {
        for (; *value; ++value) {
            const char *match = strchr(climateAlphabet, *value);
            if (!match) continue;
            size_t index = match - climateAlphabet;
            paper.drawBitmap(x, baseline - 14, climateDigits[index],
                             climateDigitsWidth, climateDigitsHeight, GxEPD_BLACK);
            x += climateAdvances[index];
        }
    }

    void drawClimate(const DisplayFrame &frame, int16_t x1, int16_t x2, int16_t labelY, int16_t valueY, bool stack) {
        paper.drawBitmap(x1, labelY, TemperatureLabel, TemperatureWidth, 7, GxEPD_BLACK);
        paper.drawBitmap(x2, labelY + (stack ? 39 : 0), HumidityLabel, HumidityWidth, 7, GxEPD_BLACK);
        if (frame.co2 == 0) {
            drawClimateValue(x1, valueY, "--");
            drawClimateValue(x2, valueY + (stack ? 39 : 0), "--");
            return;
        }
        char value[14];
        snprintf(value, sizeof(value), "%.1f^C", frame.temperature / 100.f);
        if (char *decimal = strchr(value, '.')) *decimal = ',';
        drawClimateValue(x1, valueY, value);
        snprintf(value, sizeof(value), "%.1f%%", frame.humidity / 100.f);
        if (char *decimal = strchr(value, '.')) *decimal = ',';
        drawClimateValue(x2, valueY + (stack ? 39 : 0), value);
    }

    void drawSetup(const DisplayFrame &frame) {
        // Keep all text outside the 16-pixel quiet area around the symbol.
        constexpr int16_t left = 176, top = 16;
        static_assert(128 - top - setupQRSize >= 16 && 296 - left - setupQRSize >= 16);
        paper.setFont(&FreeSansBold9pt7b);
        textAt(10, 49, frame.ssid);
        paper.setFont();
        textAt(10, 61, "Scan to join Wi-Fi");
        textAt(10, 76, "No password");
        textAt(10, 98, "Open the IP above");
        textAt(10, 110, "in your browser");
        paper.drawBitmap(left, top, setupQR, setupQRSize, setupQRSize, GxEPD_BLACK);
    }

    template <size_t GlyphBytes>
    void drawCo2Number(const DisplayFrame &frame, const uint8_t (&digits)[10][GlyphBytes],
                       int16_t width, int16_t height, int16_t x, int16_t y, bool centered = false) {
        char value[6];
        const int16_t length = frame.co2 ? snprintf(value, sizeof(value), "%u",
                                                   static_cast<unsigned>(frame.co2)) : 2;
        if (centered) x = (paper.width() - length * width) / 2;
        if (!frame.co2) {
            const int16_t dashWidth = width * 2 / 3;
            const int16_t dashX = x + (width - dashWidth) / 2;
            const int16_t dashY = y + height / 2 - 2;
            paper.fillRect(dashX, dashY, dashWidth, 4, GxEPD_BLACK);
            paper.fillRect(dashX + width, dashY, dashWidth, 4, GxEPD_BLACK);
            return;
        }
        const uint16_t color = frame.co2 >= frame.threshold ? GxEPD_RED : GxEPD_BLACK;
        for (int16_t i = 0; i < length; ++i) {
            paper.drawBitmap(x, y, digits[value[i] - '0'], width, height, color);
            x += width;
        }
    }

    void drawFullCo2(const DisplayFrame &frame) {
        paper.setFont();
        textAt(123, 24, "CO");
        paper.drawBitmap(135, 25, SubscriptTwo, 5, 7, GxEPD_BLACK);
        textAt(151, 24, "ppm");
        static_assert(5 * co2DigitWidth <= 296 && 40 + co2DigitHeight <= 128);
        drawCo2Number(frame, co2Digits, co2DigitWidth, co2DigitHeight, 0, 40, true);
    }

    void draw(const DisplayFrame &frame) {
        busySeen = false;
        paper.setFullWindow();
        paper.firstPage();
        do {
            paper.fillScreen(GxEPD_WHITE);
            drawNetwork(frame);
            if (frame.colorTest) {
                paper.setFont();
                textAt(12, 24, "DISPLAY TEST");
                paper.fillRect(12, 60, 128, 36, GxEPD_BLACK);
                paper.fillRect(156, 60, 128, 36, GxEPD_RED);
                paper.setTextColor(GxEPD_WHITE);
                textAt(55, 74, "BLACK");
                textAt(205, 74, "RED");
                continue;
            }
            if (frame.setupHint) {
                drawSetup(frame);
                continue;
            }
            if (frame.layout == 2) {
                drawFullCo2(frame);
                continue;
            }
            bool large = frame.layout == 1;
            textAt(10, 23, "CO");
            paper.drawBitmap(22, 24, SubscriptTwo, 5, 7, GxEPD_BLACK);
            textAt(33, 23, "ppm");
            bool high = frame.co2 >= frame.threshold;
            uint16_t color = high ? GxEPD_RED : GxEPD_BLACK;
            static_assert(8 + 5 * graphDigitsWidth < 146 && 37 + graphDigitsHeight < 83);
            static_assert(8 + 4 * largeDigitsWidth < 160 && 36 + largeDigitsHeight < 96);
            static_assert(8 + 5 * compactDigitsWidth < 160 && 36 + compactDigitsHeight < 96);
            if (!large) {
                drawCo2Number(frame, graphDigits, graphDigitsWidth, graphDigitsHeight, 8, 37);
            } else if (frame.co2 < 10000) {
                drawCo2Number(frame, largeDigits, largeDigitsWidth, largeDigitsHeight, 8, 36);
            } else {
                drawCo2Number(frame, compactDigits, compactDigitsWidth, compactDigitsHeight, 8, 36);
            }
            if (frame.co2) {
                paper.drawBitmap(10, large ? 96 : 83, high ? VentilateLabel : NormalLabel,
                                 high ? VentilateWidth : NormalWidth, 7, color);
            }
            paper.setTextColor(GxEPD_BLACK);
            if (large) {
                paper.drawFastVLine(160, 24, 96, GxEPD_BLACK);
                drawClimate(frame, 174, 174, 34, 60, true);
            } else {
                paper.drawFastHLine(10, 94, 127, GxEPD_BLACK);
                paper.drawFastVLine(146, 23, 99, GxEPD_BLACK);
                drawClimate(frame, 10, 77, 99, 121, false);
                drawHistory(frame);
            }
        } while (paper.nextPage());
        paper.powerOff();
        Serial.printf("[EPD] %s layout=%u IP=%s BUSY=%s\n",
                      frame.colorTest ? "Test" : frame.setupHint ? "Wi-Fi QR" : "Dashboard",
                      frame.layout, frame.ip, busySeen ? "ok" : "missing");
    }
};
