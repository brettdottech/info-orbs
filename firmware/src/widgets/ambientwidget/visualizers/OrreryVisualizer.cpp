#include "OrreryVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void OrreryVisualizer::init() {
    static constexpr int16_t kOrbits[PLANET_COUNT] = {34, 58, 82, 105};
    static constexpr uint8_t kRadii[PLANET_COUNT] = {4, 6, 7, 5};
    static constexpr float kBaseSpeeds[PLANET_COUNT] = {0.095f, 0.062f, 0.041f, 0.026f};
    static constexpr float kBaseHues[PLANET_COUNT] = {200.0f, 18.0f, 140.0f, 285.0f};

    for (int o = 0; o < NUM_SCREENS; o++) {
        for (int i = 0; i < PLANET_COUNT; i++) {
            Planet &p = m_planets[o][i];
            p.orbitR = kOrbits[i];
            p.radius = kRadii[i];
            p.angle = randFloat(0.0f, 6.283f);
            float dir = ((o + i) % 3 == 0) ? -1.0f : 1.0f;
            p.speed = dir * kBaseSpeeds[i] * (0.85f + 0.08f * static_cast<float>(o));
            p.hue = fmodf(kBaseHues[i] + static_cast<float>(o) * 32.0f, 360.0f);
            p.prevX = kOrbCx;
            p.prevY = kOrbCy;
            p.hasPrev = false;
        }
    }
    m_orbCursor = 0;
}

void OrreryVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
        uint16_t trackCol = manager.color565(26, 34, 48);
        uint16_t sunOuter = manager.color565(255, 165, 20);
        uint16_t sunCore = manager.color565(255, 240, 140);
        for (int o = 0; o < NUM_SCREENS; o++) {
            manager.selectScreen(o);
            for (int i = 0; i < PLANET_COUNT; i++) {
                manager.drawCircle(kOrbCx, kOrbCy, m_planets[o][i].orbitR, trackCol);
            }
            manager.fillCircle(kOrbCx, kOrbCy, 15, sunOuter);
            manager.fillCircle(kOrbCx, kOrbCy, 10, sunCore);
        }
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.70f : 1.0f);
    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    uint16_t trackCol = manager.color565(26, 34, 48);
    for (int i = 0; i < PLANET_COUNT; i++) {
        Planet &p = m_planets[o][i];
        if (p.hasPrev) {
            manager.fillCircle(p.prevX, p.prevY, p.radius + 1, TFT_BLACK);
            manager.drawCircle(kOrbCx, kOrbCy, p.orbitR, trackCol);
        }
        p.angle += p.speed * speedMul;
        if (p.angle > 6.283185f) {
            p.angle -= 6.283185f;
        } else if (p.angle < 0.0f) {
            p.angle += 6.283185f;
        }

        int16_t nx = kOrbCx + static_cast<int16_t>(cosf(p.angle) * p.orbitR);
        int16_t ny = kOrbCy + static_cast<int16_t>(sinf(p.angle) * p.orbitR);
        uint16_t col = hsv565(manager, p.hue, 0.85f, 0.95f);
        uint16_t hi = hsv565(manager, p.hue, 0.35f, 1.0f);
        manager.fillCircle(nx, ny, p.radius, col);
        if (p.radius >= 5) {
            manager.fillCircle(nx - 1, ny - 1, 2, hi);
        }
        p.prevX = nx;
        p.prevY = ny;
        p.hasPrev = true;
    }
}
