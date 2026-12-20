#include "BreathingVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>
#include <cstring>

using namespace AmbientCommon;

void BreathingVisualizer::init() {
    memset(m_prevR, 0, sizeof(m_prevR));
    m_orbCursor = 0;
}

void BreathingVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.65f : 1.0f);
    m_phase += 0.075f * speedMul;

    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    // Smooth ripple phase offset from Orb 1 -> Orb 5
    float p = m_phase - static_cast<float>(o) * 0.55f;
    float breath = 0.5f + 0.5f * sinf(p); // 0.0 .. 1.0
    float baseHue = fmodf(m_phase * 14.0f + static_cast<float>(o) * 24.0f, 360.0f);

    for (int i = 0; i < RING_COUNT; i++) {
        int16_t oldR = m_prevR[o][i];
        float frac = (static_cast<float>(i + 1) / static_cast<float>(RING_COUNT));
        int16_t newR = static_cast<int16_t>(18.0f + frac * (32.0f + breath * 64.0f));
        if (newR > 114) {
            newR = 114;
        }
        if (oldR > 4 && oldR != newR) {
            manager.drawSmoothArc(kOrbCx, kOrbCy, oldR, oldR - 3, 0, 360, TFT_BLACK, TFT_BLACK, false);
        }
        float val = 0.40f + 0.55f * (1.0f - frac * 0.55f) * (0.45f + 0.55f * breath);
        uint16_t col = hsv565(manager, baseHue + i * 16.0f, 0.85f, val);
        manager.drawSmoothArc(kOrbCx, kOrbCy, newR, newR - 3, 0, 360, col, TFT_BLACK, false);
        m_prevR[o][i] = newR;
    }

    // Soft pulsing center core
    int16_t coreR = static_cast<int16_t>(8.0f + breath * 8.0f);
    manager.fillCircle(kOrbCx, kOrbCy, 17, TFT_BLACK);
    manager.fillCircle(kOrbCx, kOrbCy, coreR, hsv565(manager, baseHue, 0.65f, 0.55f + 0.4f * breath));
}
