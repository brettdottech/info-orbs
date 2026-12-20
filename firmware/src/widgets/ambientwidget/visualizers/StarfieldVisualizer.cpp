#include "StarfieldVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void StarfieldVisualizer::init() {
    for (int o = 0; o < NUM_SCREENS; o++) {
        for (int i = 0; i < STAR_COUNT; i++) {
            Star &s = m_stars[o][i];
            s.x = randFloat(-110.0f, 110.0f);
            s.y = randFloat(-110.0f, 110.0f);
            if (fabsf(s.x) < 6.0f && fabsf(s.y) < 6.0f) {
                s.x = 18.0f;
            }
            s.z = randFloat(0.25f, 1.8f);
            s.prevX1 = kOrbCx;
            s.prevY1 = kOrbCy;
            s.prevX2 = kOrbCx;
            s.prevY2 = kOrbCy;
            s.hasPrev = false;
        }
    }
    m_orbCursor = 0;
}

void StarfieldVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.75f : 1.0f);
    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    for (int i = 0; i < STAR_COUNT; i++) {
        Star &s = m_stars[o][i];
        // Erase exact previous streak first
        if (s.hasPrev) {
            manager.drawLine(s.prevX1, s.prevY1, s.prevX2, s.prevY2, TFT_BLACK);
            manager.fillRect(s.prevX2 - 1, s.prevY2 - 1, 3, 3, TFT_BLACK);
        }

        float oldZ = s.z;
        s.z -= 0.055f * speedMul;

        int16_t ox = kOrbCx + static_cast<int16_t>(s.x / max(oldZ, 0.06f));
        int16_t oy = kOrbCy + static_cast<int16_t>(s.y / max(oldZ, 0.06f));
        int16_t nx = kOrbCx + static_cast<int16_t>(s.x / max(s.z, 0.05f));
        int16_t ny = kOrbCy + static_cast<int16_t>(s.y / max(s.z, 0.05f));

        if (s.z <= 0.08f || nx < 4 || nx >= kOrbW - 4 || ny < 4 || ny >= kOrbH - 4) {
            s.x = randFloat(-105.0f, 105.0f);
            s.y = randFloat(-105.0f, 105.0f);
            if (fabsf(s.x) < 8.0f && fabsf(s.y) < 8.0f) {
                s.x = 16.0f;
            }
            s.z = randFloat(1.30f, 1.90f);
            s.hasPrev = false;
            continue;
        }

        float bright = constrain(1.15f - s.z * 0.55f, 0.2f, 1.0f);
        uint8_t r = static_cast<uint8_t>(210.0f * bright);
        uint8_t g = static_cast<uint8_t>(235.0f * bright);
        uint8_t b = static_cast<uint8_t>(255.0f * bright);
        uint16_t col = manager.color565(r, g, b);

        manager.drawLine(ox, oy, nx, ny, col);
        if (s.z < 0.65f) {
            manager.fillRect(nx - 1, ny - 1, 2, 2, col);
        }
        s.prevX1 = ox;
        s.prevY1 = oy;
        s.prevX2 = nx;
        s.prevY2 = ny;
        s.hasPrev = true;
    }
}
