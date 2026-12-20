#include "AuroraVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>
#include <cstring>

using namespace AmbientCommon;

void AuroraVisualizer::init() {
    memset(m_prevY, 0, sizeof(m_prevY));
    memset(m_prevH, 0, sizeof(m_prevH));
    m_orbCursor = 0;
}

void AuroraVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
        // Sprinkle subtle distant stars in the upper dark sky
        for (int o = 0; o < NUM_SCREENS; o++) {
            manager.selectScreen(o);
            for (int s = 0; s < 14; s++) {
                int sx = 35 + static_cast<int>(esp_random() % 170U);
                int sy = 16 + static_cast<int>(esp_random() % 55U);
                manager.fillRect(sx, sy, 2, 2, manager.color565(120, 140, 175));
            }
        }
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.65f : 1.0f);
    m_phase += 0.08f * speedMul;

    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    constexpr int colW = kOrbW / AURORA_COLS;
    for (int c = 0; c < AURORA_COLS; c++) {
        float xNorm = (static_cast<float>(o * AURORA_COLS + c)) * 0.22f;
        float wave1 = sinf(m_phase + xNorm);
        float wave2 = cosf(m_phase * 0.65f - xNorm * 0.7f);
        int16_t newY = static_cast<int16_t>(86.0f + wave1 * 34.0f + wave2 * 16.0f);
        int16_t newH = static_cast<int16_t>(68.0f + (wave2 + 1.0f) * 26.0f);
        int16_t x0 = static_cast<int16_t>(c * colW);

        // Erase only the exposed strips outside [newY, newY + newH]
        int16_t oldY = m_prevY[o][c];
        int16_t oldH = m_prevH[o][c];
        if (oldH > 0) {
            if (oldY < newY) {
                int16_t topClear = min<int16_t>(oldH, static_cast<int16_t>(newY - oldY));
                if (topClear > 0) {
                    manager.fillRect(x0, oldY, colW - 2, topClear, TFT_BLACK);
                }
            }
            int16_t oldBot = oldY + oldH;
            int16_t newBot = newY + newH;
            if (oldBot > newBot) {
                int16_t botStart = max<int16_t>(oldY, newBot);
                int16_t botClear = oldBot - botStart;
                if (botClear > 0) {
                    manager.fillRect(x0, botStart, colW - 2, botClear, TFT_BLACK);
                }
            }
        }

        // Draw 3-band vertical aurora curtain (violet top -> emerald/cyan core -> deep teal base)
        float baseHue = fmodf(135.0f + 55.0f * sinf(m_phase * 0.35f + xNorm * 0.5f) + 360.0f, 360.0f);
        int16_t band1 = newH / 3;
        int16_t band2 = newH / 3;
        int16_t band3 = newH - band1 - band2;

        uint16_t topCol = hsv565(manager, baseHue + 95.0f, 0.85f, 0.45f);
        uint16_t midCol = hsv565(manager, baseHue, 0.92f, 0.95f);
        uint16_t botCol = hsv565(manager, baseHue - 20.0f, 0.90f, 0.42f);

        manager.fillRect(x0, newY, colW - 2, band1, topCol);
        manager.fillRect(x0, newY + band1, colW - 2, band2, midCol);
        manager.fillRect(x0, newY + band1 + band2, colW - 2, band3, botCol);

        m_prevY[o][c] = newY;
        m_prevH[o][c] = newH;
    }
}
