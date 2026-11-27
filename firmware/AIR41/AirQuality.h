#pragma once

#include <stdint.h>

enum class Co2Level : uint8_t { Unknown, Normal, Elevated, High };

constexpr Co2Level co2Level(uint16_t ppm, uint16_t watch, uint16_t high) {
    if (!ppm) return Co2Level::Unknown;
    if (ppm >= high) return Co2Level::High;
    return ppm >= watch ? Co2Level::Elevated : Co2Level::Normal;
}

class Exceedance {
public:
    void sample(Co2Level level, uint64_t nowMs) {
        if (level != Co2Level::High) {
            reset();
            return;
        }
        if (!since || nowMs - last >= 30000) since = nowMs;
        last = nowMs;
    }

    void reset() { since = 0; }

    uint32_t seconds(uint64_t nowMs) const {
        return since && nowMs - last < 30000 ? (nowMs - since) / 1000 : 0;
    }

private:
    uint64_t since = 0;
    uint64_t last = 0;
};

// Eight consecutive completed minute averages, oldest first. Zero means no forecast.
inline uint8_t minutesToCo2Threshold(const uint16_t (&minutes)[8], uint16_t current,
                                     uint16_t threshold) {
    if (!current || current >= threshold) return 0;
    int32_t sum = 0, squares = 0, product = 0;
    for (int32_t i = 0; i < 8; ++i) {
        const int32_t delta = static_cast<int32_t>(minutes[i]) - minutes[0];
        // Reject gaps and sharp changes before accumulating the regression.
        if (!minutes[i] || delta < -2000 || delta > 2000) return 0;
        sum += delta;
        squares += delta * delta;
        product += (2 * i - 7) * delta;
    }
    // The centered time coordinates are -3.5..3.5, with squared sum 42.
    if (product < 168) return 0; // Require at least +2 ppm/min.
    const int64_t fit = static_cast<int64_t>(product) * product;
    const int64_t variance = 8LL * squares - static_cast<int64_t>(sum) * sum;
    if (fit * 5 < 84 * variance) return 0; // R² must be at least 0.8.
    // Suppress an old rising trend when the latest reading departs from it.
    const float slope = product / 84.f;
    const float expected = minutes[0] + sum / 8.f + slope * 4.f;
    if (current < expected - 50 || current > expected + 50) return 0;
    const uint32_t eta = ((threshold - current) * 84U + product - 1) / product;
    return eta <= 60 ? eta : 0;
}
