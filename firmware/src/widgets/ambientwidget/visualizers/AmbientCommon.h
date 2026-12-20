#ifndef AMBIENT_COMMON_H
#define AMBIENT_COMMON_H

#include "ScreenManager.h"
#include <Arduino.h>
#include <cmath>

namespace AmbientCommon {

    constexpr int kOrbW = 240;
    constexpr int kOrbH = 240;
    constexpr int kOrbCx = 120;
    constexpr int kOrbCy = 120;

    inline float randFloat(float lo, float hi) {
        uint32_t r = esp_random() & 0xFFFFU;
        return lo + (static_cast<float>(r) / 65535.0f) * (hi - lo);
    }

    inline uint16_t hsv565(ScreenManager &manager, float hDeg, float s, float v) {
        while (hDeg < 0.0f) {
            hDeg += 360.0f;
        }
        while (hDeg >= 360.0f) {
            hDeg -= 360.0f;
        }
        float c = v * s;
        float x = c * (1.0f - fabsf(fmodf(hDeg / 60.0f, 2.0f) - 1.0f));
        float m = v - c;
        float rf = 0.0f, gf = 0.0f, bf = 0.0f;
        if (hDeg < 60.0f) {
            rf = c;
            gf = x;
        } else if (hDeg < 120.0f) {
            rf = x;
            gf = c;
        } else if (hDeg < 180.0f) {
            gf = c;
            bf = x;
        } else if (hDeg < 240.0f) {
            gf = x;
            bf = c;
        } else if (hDeg < 300.0f) {
            rf = x;
            bf = c;
        } else {
            rf = c;
            bf = x;
        }
        uint8_t r = static_cast<uint8_t>(constrain(static_cast<int>((rf + m) * 255.0f), 0, 255));
        uint8_t g = static_cast<uint8_t>(constrain(static_cast<int>((gf + m) * 255.0f), 0, 255));
        uint8_t b = static_cast<uint8_t>(constrain(static_cast<int>((bf + m) * 255.0f), 0, 255));
        return manager.color565(r, g, b);
    }

} // namespace AmbientCommon

#endif // AMBIENT_COMMON_H
