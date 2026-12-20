#include "RadarVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>
#include <cstring>

using namespace AmbientCommon;

void RadarVisualizer::init() {
    memset(m_prevEndX, 0, sizeof(m_prevEndX));
    memset(m_prevEndY, 0, sizeof(m_prevEndY));
    memset(m_hasPrev, 0, sizeof(m_hasPrev));
    for (int o = 0; o < NUM_SCREENS; o++) {
        m_angle[o] = static_cast<float>(o) * 1.15f;
        for (int b = 0; b < BLIP_COUNT; b++) {
            Blip &bl = m_blips[o][b];
            bl.angle = randFloat(0.0f, 6.283185f);
            bl.dist = static_cast<int16_t>(randFloat(26.0f, 98.0f));
            bl.x = kOrbCx + static_cast<int16_t>(cosf(bl.angle) * bl.dist);
            bl.y = kOrbCy + static_cast<int16_t>(sinf(bl.angle) * bl.dist);
            bl.brightness = 0.0f;
        }
    }
    m_orbCursor = 0;
}

void RadarVisualizer::drawGrid(ScreenManager &manager) {
    uint16_t gridCol = manager.color565(0, 52, 24);
    manager.drawCircle(kOrbCx, kOrbCy, 36, gridCol);
    manager.drawCircle(kOrbCx, kOrbCy, 72, gridCol);
    manager.drawCircle(kOrbCx, kOrbCy, 108, gridCol);
    manager.drawLine(kOrbCx - 108, kOrbCy, kOrbCx + 108, kOrbCy, gridCol);
    manager.drawLine(kOrbCx, kOrbCy - 108, kOrbCx, kOrbCy + 108, gridCol);
}

void RadarVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    constexpr int16_t kBeamR = 107;
    if (reset) {
        manager.clearAllScreens();
        init();
        for (int o = 0; o < NUM_SCREENS; o++) {
            manager.selectScreen(o);
            drawGrid(manager);
            manager.fillCircle(kOrbCx, kOrbCy, 3, manager.color565(40, 255, 110));
        }
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.70f : 1.0f);
    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    // Erase oldest trail ray and repair grid
    if (m_hasPrev[o]) {
        manager.drawLine(kOrbCx, kOrbCy, m_prevEndX[o][2], m_prevEndY[o][2], TFT_BLACK);
        drawGrid(manager);
    }

    float step = 0.14f * speedMul;
    float prevA = m_angle[o];
    m_angle[o] = fmodf(m_angle[o] + step, 6.283185f);

    float a0 = m_angle[o];
    float a1 = fmodf(a0 - step + 6.283185f, 6.283185f);
    float a2 = fmodf(a0 - step * 2.0f + 6.283185f, 6.283185f);

    int16_t x0 = kOrbCx + static_cast<int16_t>(cosf(a0) * kBeamR);
    int16_t y0 = kOrbCy + static_cast<int16_t>(sinf(a0) * kBeamR);
    int16_t x1 = kOrbCx + static_cast<int16_t>(cosf(a1) * kBeamR);
    int16_t y1 = kOrbCy + static_cast<int16_t>(sinf(a1) * kBeamR);
    int16_t x2 = kOrbCx + static_cast<int16_t>(cosf(a2) * kBeamR);
    int16_t y2 = kOrbCy + static_cast<int16_t>(sinf(a2) * kBeamR);

    manager.drawLine(kOrbCx, kOrbCy, x2, y2, manager.color565(0, 85, 32));
    manager.drawLine(kOrbCx, kOrbCy, x1, y1, manager.color565(10, 175, 70));
    manager.drawLine(kOrbCx, kOrbCy, x0, y0, manager.color565(120, 255, 160));

    m_prevEndX[o][0] = x0;
    m_prevEndY[o][0] = y0;
    m_prevEndX[o][1] = x1;
    m_prevEndY[o][1] = y1;
    m_prevEndX[o][2] = x2;
    m_prevEndY[o][2] = y2;
    m_hasPrev[o] = true;

    // Update blips: ping bright when sweep crosses them, then decay smoothly
    for (int b = 0; b < BLIP_COUNT; b++) {
        Blip &bl = m_blips[o][b];
        float diff = fabsf(bl.angle - a0);
        if (diff > 3.14159f) {
            diff = 6.283185f - diff;
        }
        bool swept = (diff < step * 1.15f) ||
                     (prevA > a0 && (bl.angle >= prevA || bl.angle <= a0));
        if (swept) {
            bl.brightness = 1.0f;
        } else if (bl.brightness > 0.0f) {
            bl.brightness -= 0.032f * speedMul;
            if (bl.brightness <= 0.02f) {
                bl.brightness = 0.0f;
                manager.fillCircle(bl.x, bl.y, 4, TFT_BLACK);
                // Occasionally relocate faded blip for a living radar feel
                if ((esp_random() % 3U) == 0U) {
                    bl.angle = randFloat(0.0f, 6.283185f);
                    bl.dist = static_cast<int16_t>(randFloat(26.0f, 98.0f));
                    bl.x = kOrbCx + static_cast<int16_t>(cosf(bl.angle) * bl.dist);
                    bl.y = kOrbCy + static_cast<int16_t>(sinf(bl.angle) * bl.dist);
                }
            }
        }
        if (bl.brightness > 0.0f) {
            uint8_t g = static_cast<uint8_t>(255.0f * bl.brightness);
            uint8_t r = static_cast<uint8_t>(110.0f * bl.brightness * bl.brightness);
            manager.fillCircle(bl.x, bl.y, (bl.brightness > 0.65f) ? 4 : 3, manager.color565(r, g, r / 2));
        }
    }

    manager.fillCircle(kOrbCx, kOrbCy, 3, manager.color565(120, 255, 160));
}
