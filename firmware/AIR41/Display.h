#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <GxEPD2_3C.h>
#include "Labels.h"
#include "AirQuality.h"
#include "SetupQR.h"
#include "Co2Digits.h"
#include "Co2PixelDigits.h"

enum class NetworkMode : uint8_t { Waiting, Station, AccessPoint };

enum class ScreenMetric : uint8_t { Off, Co2, Temperature, Humidity };

struct CustomScreen {
    ScreenMetric main = ScreenMetric::Co2;
    ScreenMetric left = ScreenMetric::Temperature;
    ScreenMetric right = ScreenMetric::Humidity;
    uint8_t graph = 1;

    bool valid() const {
        return main != ScreenMetric::Off && main <= ScreenMetric::Humidity
            && left <= ScreenMetric::Humidity && right <= ScreenMetric::Humidity && graph <= 1;
    }

    bool shows(ScreenMetric metric) const {
        return main == metric || left == metric || right == metric;
    }

    bool operator==(const CustomScreen &other) const {
        return main == other.main && left == other.left && right == other.right && graph == other.graph;
    }
};

struct DisplayFrame {
    static constexpr uint16_t historyLength = 360;
    uint16_t history[historyLength];
    char ip[16];
    uint16_t co2;
    uint16_t threshold;
    uint16_t aboveMinutes;
    Co2Level level;
    uint16_t humidity;
    int16_t temperature;
    uint8_t layout;
    uint8_t forecastMinutes;
    CustomScreen custom;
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
        DisplayFrame frame, showing{};
        bool hasFrame = false;
        while (true) {
            if (xQueueReceive(self.queue, &frame, portMAX_DELAY) != pdPASS) continue;
            if (hasFrame && sameVisibleFrame(frame, showing)) continue;
            self.draw(frame);
            showing = frame;
            hasFrame = true;
        }
    }

    static bool sameVisibleFrame(const DisplayFrame &a, const DisplayFrame &b) {
        if (a.colorTest || b.colorTest || a.mode != b.mode || a.setupHint != b.setupHint
            || strcmp(a.ip, b.ip) || a.level != b.level || a.aboveMinutes != b.aboveMinutes) return false;
        if (!a.setupHint && (a.layout != b.layout || a.forecastMinutes != b.forecastMinutes
            || (a.forecastMinutes && a.threshold != b.threshold))) return false;

        const bool custom = !a.setupHint && a.layout == 3;
        if (custom && !(a.custom == b.custom)) return false;
        if ((!custom || a.custom.shows(ScreenMetric::Co2)) && a.co2 != b.co2) return false;
        if (!a.setupHint && a.layout == 2) return true;
        if ((!custom || a.custom.shows(ScreenMetric::Temperature))
            && lroundf(a.temperature / 10.f) != lroundf(b.temperature / 10.f)) return false;
        if ((!custom || a.custom.shows(ScreenMetric::Humidity))
            && lroundf(a.humidity / 10.f) != lroundf(b.humidity / 10.f)) return false;
        return a.setupHint || a.layout == 1 || (custom && !a.custom.graph)
            || (a.threshold == b.threshold && memcmp(a.history, b.history, sizeof(a.history)) == 0);
    }

    static void recordBusy(const void *argument) {
        const_cast<PaperDisplay *>(static_cast<const PaperDisplay *>(argument))->busySeen = true;
        delay(1);
    }

    static int16_t textWidth(const char *text) {
        int16_t width = 0;
        for (; *text; ++text) {
            if (const char *glyph = strchr(statusAlphabet, *text)) {
                width += statusTextAdvances[glyph - statusAlphabet];
            }
        }
        return width;
    }

    void textAt(int16_t x, int16_t y, const char *text, uint16_t color = GxEPD_BLACK) {
        for (; *text; ++text) {
            if (const char *glyph = strchr(statusAlphabet, *text)) {
                const size_t index = glyph - statusAlphabet;
                paper.drawBitmap(x, y, statusText[index], statusTextWidth, statusTextHeight, color);
                x += statusTextAdvances[index];
            }
        }
    }

    void drawNetwork(const DisplayFrame &frame) {
        if (frame.mode == NetworkMode::Station) {
            paper.fillCircle(10, 7, 2, GxEPD_BLACK);
            textAt(17, 4, "Wi-Fi");
            paper.drawBitmap(51, 4, ConnectedLabel, ConnectedLabelWidth, ConnectedLabelHeight, GxEPD_BLACK);
        } else if (frame.mode == NetworkMode::AccessPoint) {
            paper.drawCircle(10, 7, 2, GxEPD_BLACK);
            paper.drawBitmap(17, 4, AccessPointLabel, AccessPointLabelWidth, AccessPointLabelHeight, GxEPD_BLACK);
        } else {
            paper.drawBitmap(10, 4, ConnectingLabel, ConnectingLabelWidth, ConnectingLabelHeight, GxEPD_BLACK);
        }
        if (frame.setupHint) {
            textAt(10, 19, frame.ip);
            paper.drawFastHLine(8, 15, 137, GxEPD_BLACK);
        } else {
            const int16_t ipX = 286 - textWidth(frame.ip);
            if (frame.forecastMinutes) {
                char hint[17];
                snprintf(hint, sizeof(hint), "%u: ~%um", frame.threshold, frame.forecastMinutes);
                const int16_t width = textWidth(hint);
                constexpr int16_t hintStart = 51 + ConnectedLabelWidth + 6;
                if (hintStart + width + 3 <= ipX) textAt((hintStart + ipX - width) / 2, 4, hint);
            }
            textAt(ipX, 4, frame.ip);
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
        paper.drawBitmap(156, 25, HistoryLabel, HistoryLabelWidth, HistoryLabelHeight, GxEPD_BLACK);
        paper.drawFastVLine(left, top, bottom - top + 1, GxEPD_BLACK);
        paper.drawFastHLine(left, bottom, right - left + 1, GxEPD_BLACK);
        char label[6];
        snprintf(label, sizeof(label), "%lu", static_cast<unsigned long>(upper));
        textAt(left - 3 - textWidth(label), top - 4, label);
        snprintf(label, sizeof(label), "%u", static_cast<unsigned>(lower));
        textAt(left - 3 - textWidth(label), bottom - 4, label);
        if (frame.threshold < upper) {
            int16_t at = ppmY(frame.threshold);
            if (at > top + 8 && at < bottom - 8) {
                snprintf(label, sizeof(label), "%u", static_cast<unsigned>(frame.threshold));
                textAt(left - 3 - textWidth(label), at - 4, label);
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
        paper.drawBitmap(left, 114, PastLabel, PastLabelWidth, PastLabelHeight, GxEPD_BLACK);
        paper.drawBitmap(right - NowLabelWidth + 2, 114, NowLabel, NowLabelWidth, NowLabelHeight, GxEPD_BLACK);
    }

    void drawClimateValue(int16_t x, int16_t baseline, const char *value, bool large) {
        for (; *value; ++value) {
            const char *match = strchr(climateAlphabet, *value);
            if (!match) continue;
            size_t index = match - climateAlphabet;
            if (large) {
                paper.drawBitmap(x, baseline - climateLargeDigitsBaseline, climateLargeDigits[index],
                                 climateLargeDigitsWidth, climateLargeDigitsHeight, GxEPD_BLACK);
                x += climateLargeDigitsAdvances[index];
            } else {
                paper.drawBitmap(x, baseline - climateDigitsBaseline, climateDigits[index],
                                 climateDigitsWidth, climateDigitsHeight, GxEPD_BLACK);
                x += climateDigitsAdvances[index];
            }
        }
    }

    void drawClimate(const DisplayFrame &frame, int16_t x1, int16_t x2,
                     int16_t labelY, int16_t valueY, bool stack) {
        const int16_t row = stack ? 53 : 0;
        paper.drawBitmap(x1, labelY, TemperatureLabel, TemperatureLabelWidth, TemperatureLabelHeight, GxEPD_BLACK);
        paper.drawBitmap(x2, labelY + row, HumidityLabel, HumidityLabelWidth, HumidityLabelHeight, GxEPD_BLACK);
        if (!frame.co2) {
            drawClimateValue(x1, valueY, "--", stack);
            drawClimateValue(x2, valueY + row, "--", stack);
            return;
        }
        char value[14];
        snprintf(value, sizeof(value), "%.1f^C", frame.temperature / 100.f);
        if (char *decimal = strchr(value, '.')) *decimal = ',';
        drawClimateValue(x1, valueY, value, stack);
        snprintf(value, sizeof(value), "%.1f%%", frame.humidity / 100.f);
        if (char *decimal = strchr(value, '.')) *decimal = ',';
        drawClimateValue(x2, valueY + row, value, stack);
    }

    void drawTimer(const DisplayFrame &frame, int16_t x, int16_t y) {
        if (frame.level != Co2Level::High) return;
        char label[8] = "<1m";
        if (frame.aboveMinutes) snprintf(label, sizeof(label), "%um", static_cast<unsigned>(frame.aboveMinutes));
        textAt(x, y, label, GxEPD_RED);
    }

    void drawLevel(const DisplayFrame &frame, int16_t x, int16_t y, bool stacked = false, bool timer = true) {
        static_assert(LevelHighWidth + 4 + 6 * 6 <= 136);
        switch (frame.level) {
        case Co2Level::Normal:
            paper.drawBitmap(x, y, LevelNormal, LevelNormalWidth, LevelNormalHeight, GxEPD_BLACK);
            break;
        case Co2Level::Elevated:
            paper.drawBitmap(x, y, LevelElevated, LevelElevatedWidth, LevelElevatedHeight, GxEPD_BLACK);
            break;
        case Co2Level::High:
            paper.drawBitmap(x, y, LevelHigh, LevelHighWidth, LevelHighHeight, GxEPD_RED);
            if (timer) drawTimer(frame, stacked ? x : x + LevelHighWidth + 4, stacked ? y + 13 : y);
            break;
        default:
            break;
        }
    }

    void drawSetup(const DisplayFrame &frame, uint16_t alertColor) {
        constexpr int16_t left = 176, top = 15, labelY = 120, dividerX = 145;
        // Leave at least four modules of white space around the QR code.
        static_assert(labelY - top - setupQRSize >= 15 && 296 - left - setupQRSize >= 15);
        static_assert(left - dividerX > 15 && labelY + ScanLabelHeight <= 128);
        drawLevel(frame, 54, 36, false, false);
        drawTimer(frame, 99, 19);
        paper.drawBitmap(8, 36, Co2PpmLabel, Co2PpmLabelWidth, Co2PpmLabelHeight, GxEPD_BLACK);
        drawCo2Number(frame, graphDigits, graphDigitsWidth, graphDigitsHeight, 8, 47, alertColor);
        paper.drawFastHLine(8, 91, 127, GxEPD_BLACK);
        paper.drawFastVLine(dividerX, 25, 95, GxEPD_BLACK);
        drawClimate(frame, 8, 75, 97, 121, false);
        paper.drawBitmap(left, top, setupQR, setupQRSize, setupQRSize, GxEPD_BLACK);
        paper.drawBitmap(left + (setupQRSize - ScanLabelWidth) / 2, labelY,
                         ScanLabel, ScanLabelWidth, ScanLabelHeight, GxEPD_BLACK);
    }

    template <size_t GlyphBytes>
    void drawNumber(const char *value, const uint8_t (&digits)[sizeof(numberAlphabet) - 1][GlyphBytes],
                    int16_t width, int16_t height, int16_t x, int16_t y, uint16_t color) {
        for (; *value; ++value) {
            const char *glyph = strchr(numberAlphabet, *value);
            if (!glyph) continue;
            paper.drawBitmap(x, y, digits[glyph - numberAlphabet], width, height, color);
            x += *value == '-' ? width / 2 : *value == ',' ? width / 3 : width;
        }
    }

    template <size_t GlyphBytes>
    void drawCo2Number(const DisplayFrame &frame, const uint8_t (&digits)[sizeof(numberAlphabet) - 1][GlyphBytes],
                       int16_t width, int16_t height, int16_t x, int16_t y, uint16_t color) {
        char value[6] = "--";
        if (frame.co2) snprintf(value, sizeof(value), "%u", static_cast<unsigned>(frame.co2));
        drawNumber(value, digits, width, height, x, y, frame.co2 ? color : GxEPD_BLACK);
    }

    void metricLabel(ScreenMetric metric, int16_t x, int16_t y, bool primary) {
        if (metric == ScreenMetric::Co2) {
            paper.drawBitmap(x, y, Co2PpmLabel, Co2PpmLabelWidth, Co2PpmLabelHeight, GxEPD_BLACK);
        } else if (metric == ScreenMetric::Temperature) {
            paper.drawBitmap(x, y, TemperatureLabel, TemperatureLabelWidth, TemperatureLabelHeight, GxEPD_BLACK);
            if (primary) textAt(x + TemperatureLabelWidth + 5, y, "^C");
        } else {
            paper.drawBitmap(x, y, HumidityLabel, HumidityLabelWidth, HumidityLabelHeight, GxEPD_BLACK);
            if (primary) textAt(x + HumidityLabelWidth + 5, y, "%");
        }
    }

    void metricValue(const DisplayFrame &frame, ScreenMetric metric, char (&value)[16], bool units) {
        if (!frame.co2) {
            strcpy(value, "--");
        } else if (metric == ScreenMetric::Co2) {
            snprintf(value, sizeof(value), "%u", static_cast<unsigned>(frame.co2));
        } else {
            const bool temperature = metric == ScreenMetric::Temperature;
            const int32_t centi = temperature ? frame.temperature : frame.humidity;
            const long tenths = lroundf(centi / 10.f);
            const unsigned long magnitude = labs(tenths);
            snprintf(value, sizeof(value), "%s%lu,%lu%s", tenths < 0 ? "-" : "",
                     magnitude / 10, magnitude % 10, !units ? "" : temperature ? "^C" : "%");
        }
    }

    void drawSmallMetric(const DisplayFrame &frame, ScreenMetric metric, int16_t x) {
        if (metric == ScreenMetric::Off) return;
        char value[16];
        metricLabel(metric, x, 96, false);
        metricValue(frame, metric, value, true);
        drawClimateValue(x, 120, value, false);
    }

    void drawCustom(const DisplayFrame &frame, uint16_t alertColor) {
        const auto &config = frame.custom;
        const bool small = config.left != ScreenMetric::Off || config.right != ScreenMetric::Off;
        const uint16_t color = config.main == ScreenMetric::Co2 ? alertColor : GxEPD_BLACK;
        char value[16];
        metricLabel(config.main, 8, 23, true);
        metricValue(frame, config.main, value, false);
        static_assert(8 + 5 * graphDigitsWidth <= 145 && 8 + 5 * co2DigitsWidth <= 296);
        static_assert(36 + co2DigitsHeight < 115);
        if (config.graph) {
            drawNumber(value, graphDigits, graphDigitsWidth, graphDigitsHeight, 8, small ? 36 : 48, color);
            paper.drawFastVLine(147, 23, 99, GxEPD_BLACK);
            drawHistory(frame);
        } else if (small) {
            const auto &digits = config.main == ScreenMetric::Co2 ? largeCo2Pixels : largeDigits;
            drawNumber(value, digits, largeDigitsWidth, largeDigitsHeight, 8, 34, color);
        } else {
            const auto &digits = config.main == ScreenMetric::Co2 ? fullCo2Pixels : co2Digits;
            drawNumber(value, digits, co2DigitsWidth, co2DigitsHeight, 8, 36, color);
        }
        drawLevel(frame, config.graph || !small ? 8 : 193, small ? 79 : 115);
        if (small) {
            paper.drawFastHLine(8, 89, config.graph ? 130 : 280, GxEPD_BLACK);
            drawSmallMetric(frame, config.left, 8);
            drawSmallMetric(frame, config.right, config.graph ? 75 : 149);
        }
    }

    void drawFullCo2(const DisplayFrame &frame, uint16_t alertColor) {
        constexpr int16_t dividerX = 226;
        constexpr int16_t levelX = dividerX + 6;
        static_assert(8 + 4 * co2DigitsWidth <= dividerX && 8 + 5 * co2CompactDigitsWidth <= dividerX);
        static_assert(34 + co2DigitsHeight <= 128 && 34 + co2CompactDigitsHeight <= 128);
        static_assert(243 + Co2LabelWidth <= 296 && 243 + PpmLabelWidth <= 296);
        static_assert(levelX + LevelHighWidth <= 296);
        if (frame.co2 < 10000) {
            drawCo2Number(frame, fullCo2Pixels, co2DigitsWidth, co2DigitsHeight, 8, 34, GxEPD_BLACK);
        } else {
            drawCo2Number(frame, fullCompactCo2Pixels, co2CompactDigitsWidth, co2CompactDigitsHeight,
                          8, 34, GxEPD_BLACK);
        }
        if (frame.level == Co2Level::Elevated) paper.drawRect(dividerX, 32, 5, 86, GxEPD_BLACK);
        else paper.fillRect(dividerX, 32, 5, 86, alertColor);
        paper.drawBitmap(243, 45, Co2Label, Co2LabelWidth, Co2LabelHeight, GxEPD_BLACK);
        paper.drawBitmap(243, 76, PpmLabel, PpmLabelWidth, PpmLabelHeight, GxEPD_BLACK);
        drawLevel(frame, levelX, 97, true);
    }

    void drawLarge(const DisplayFrame &frame, bool high) {
        static_assert(21 + 4 * largeDigitsWidth <= 202 && 21 + 5 * compactDigitsWidth <= 202);
        static_assert(42 + largeDigitsHeight <= 103 && 42 + compactDigitsHeight <= 103);
        paper.drawBitmap(21, 25, Co2PpmLabel, Co2PpmLabelWidth, Co2PpmLabelHeight, GxEPD_BLACK);
        if (frame.co2 < 10000) {
            drawCo2Number(frame, largeCo2Pixels, largeDigitsWidth, largeDigitsHeight, 21, 42, GxEPD_BLACK);
        } else {
            drawCo2Number(frame, largeCompactCo2Pixels, compactDigitsWidth, compactDigitsHeight, 21, 42, GxEPD_BLACK);
        }
        if (high) {
            paper.fillRect(8, 28, 6, 66, GxEPD_RED);
            paper.fillRect(21, 103, 85, 17, GxEPD_RED);
            paper.drawBitmap(21 + (85 - LevelHighWidth) / 2, 108, LevelHigh,
                             LevelHighWidth, LevelHighHeight, GxEPD_WHITE);
            drawTimer(frame, 112, 108);
        } else {
            if (frame.level == Co2Level::Elevated) paper.drawRect(8, 28, 6, 66, GxEPD_BLACK);
            drawLevel(frame, 21, 108);
        }
        paper.drawFastHLine(202, 67, 87, GxEPD_BLACK);
        drawClimate(frame, 203, 203, 25, 56, true);
    }

    void drawSummary(const DisplayFrame &frame, uint16_t alertColor) {
        static_assert(8 + 5 * graphDigitsWidth < 145 && 47 + graphDigitsHeight <= 91);
        paper.drawBitmap(8, 23, Co2PpmLabel, Co2PpmLabelWidth, Co2PpmLabelHeight, GxEPD_BLACK);
        drawCo2Number(frame, graphDigits, graphDigitsWidth, graphDigitsHeight, 8, 36, alertColor);
        drawLevel(frame, 8, 79);
        paper.drawFastHLine(8, 89, 130, GxEPD_BLACK);
        paper.drawFastVLine(147, 23, 99, GxEPD_BLACK);
        drawClimate(frame, 8, 75, 96, 120, false);
        drawHistory(frame);
    }

    void draw(const DisplayFrame &frame) {
        busySeen = false;
        paper.setFullWindow();
        paper.firstPage();
        do {
            paper.fillScreen(GxEPD_WHITE);
            drawNetwork(frame);
            if (frame.colorTest) {
                textAt(12, 24, "DISPLAY TEST");
                paper.fillRect(12, 60, 128, 36, GxEPD_BLACK);
                paper.fillRect(156, 60, 128, 36, GxEPD_RED);
                textAt(55, 74, "BLACK", GxEPD_WHITE);
                textAt(205, 74, "RED", GxEPD_WHITE);
                continue;
            }
            const bool high = frame.level == Co2Level::High;
            const uint16_t alertColor = high ? GxEPD_RED : GxEPD_BLACK;
            if (frame.setupHint) {
                drawSetup(frame, alertColor);
            } else if (frame.layout == 3) {
                drawCustom(frame, alertColor);
            } else if (frame.layout == 2) {
                drawFullCo2(frame, alertColor);
            } else if (frame.layout == 1) {
                drawLarge(frame, high);
            } else {
                drawSummary(frame, alertColor);
            }
        } while (paper.nextPage());
        paper.powerOff();
        Serial.printf("[EPD] %s layout=%u IP=%s BUSY=%s\n",
                      frame.colorTest ? "Test" : frame.setupHint ? "Wi-Fi QR" : "Dashboard",
                      frame.layout, frame.ip, busySeen ? "ok" : "missing");
    }
};
