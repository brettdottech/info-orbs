#include "EmbersVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void EmbersVisualizer::init() {
    for (int o = 0; o < NUM_SCREENS; o++) {
        for (int i = 0; i < EMBER_COUNT; i++) {
            Ember &e = m_embers[o][i];
            e.x = randFloat(38.0f, 202.0f);
            e.y = randFloat(40.0f, 228.0f);
            e.vy = randFloat(1.4f, 4.2f);
            e.driftPhase = randFloat(0.0f, 6.283f);
            e.life = (232.0f - e.y) / 210.0f;
            e.prevX = static_cast<int16_t>(e.x);
            e.prevY = static_cast<int16_t>(e.y);
            e.prevR = 2;
        }
    }
    m_orbCursor = 0;
}

void EmbersVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
        // Warm glowing hearth bed along the bottom of each orb
        for (int o = 0; o < NUM_SCREENS; o++) {
            manager.selectScreen(o);
            manager.fillRect(0, 220, kOrbW, 20, manager.color565(90, 18, 0));
            manager.fillRect(0, 212, kOrbW, 8, manager.color565(50, 8, 0));
        }
    }

    const float speedMul = (speedPreset == 0) ? 0.6f : ((speedPreset == 2) ? 1.55f : 1.0f);
    m_phase += 0.14f * speedMul;

    // Update 1 orb per pass for silky responsiveness across all 5 displays
    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    // Subtle hearth flicker at bottom
    int glow = 85 + static_cast<int>(25.0f * sinf(m_phase * 1.7f + o * 1.3f));
    manager.fillRect(40, 224, 160, 16, manager.color565(static_cast<uint8_t>(glow + 40), static_cast<uint8_t>(glow / 3), 0));

    for (int i = 0; i < EMBER_COUNT; i++) {
        Ember &e = m_embers[o][i];
        // Erase previous ember cleanly
        if (e.prevY < 210) {
            manager.fillCircle(e.prevX, e.prevY, e.prevR + 1, TFT_BLACK);
        }

        e.y -= e.vy * speedMul;
        e.x += sinf(m_phase + e.driftPhase + e.y * 0.04f) * 1.3f;
        e.life = (224.0f - e.y) / 205.0f;

        if (e.y < 14.0f || e.x < 16.0f || e.x > 224.0f || e.life > 1.0f) {
            e.x = randFloat(55.0f, 185.0f);
            e.y = randFloat(206.0f, 220.0f);
            e.vy = randFloat(1.5f, 4.4f);
            e.driftPhase = randFloat(0.0f, 6.283f);
            e.life = 0.0f;
        }

        // Cool from bright yellow-white -> orange -> crimson as it rises
        uint8_t r = 255;
        uint8_t g = 0;
        uint8_t b = 0;
        if (e.life < 0.25f) {
            g = static_cast<uint8_t>(220 - e.life * 280.0f);
            b = static_cast<uint8_t>(110 - e.life * 440.0f);
        } else if (e.life < 0.65f) {
            float t = (e.life - 0.25f) / 0.40f;
            g = static_cast<uint8_t>(150.0f * (1.0f - t));
        } else {
            float t = (e.life - 0.65f) / 0.35f;
            r = static_cast<uint8_t>(255.0f * (1.0f - t * 0.78f));
        }
        uint8_t rad = (e.life < 0.3f) ? 4 : ((e.life < 0.7f) ? 3 : 2);
        int16_t ix = static_cast<int16_t>(e.x);
        int16_t iy = static_cast<int16_t>(e.y);
        manager.fillCircle(ix, iy, rad, manager.color565(r, g, b));
        e.prevX = ix;
        e.prevY = iy;
        e.prevR = rad;
    }
}
