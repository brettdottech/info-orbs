#include "DvdVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void DvdVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset, bool isVertical) {
    constexpr float kLongLen = static_cast<float>(NUM_SCREENS * kOrbW); // 1200
    constexpr int16_t kLogoW = 78;
    constexpr int16_t kLogoH = 42;
    const float minX = isVertical ? 40.0f : 24.0f;
    const float maxX = isVertical ? (200.0f - kLogoW) : (kLongLen - 24.0f - kLogoW);
    const float minY = isVertical ? 24.0f : 44.0f;
    const float maxY = isVertical ? (kLongLen - 24.0f - kLogoH) : (196.0f - kLogoH);

    if (reset) {
        manager.clearAllScreens();
        m_x = isVertical ? randFloat(52.0f, 100.0f) : randFloat(200.0f, 900.0f);
        m_y = isVertical ? randFloat(200.0f, 900.0f) : randFloat(65.0f, 135.0f);
        m_vx = isVertical ? ((esp_random() & 1U) ? 3.5f : -3.5f) : ((esp_random() & 1U) ? 6.2f : -6.2f);
        m_vy = isVertical ? ((esp_random() & 1U) ? 6.2f : -6.2f) : ((esp_random() & 1U) ? 3.5f : -3.5f);
        m_prevX = static_cast<int16_t>(m_x);
        m_prevY = static_cast<int16_t>(m_y);
        m_hue = randFloat(0.0f, 359.0f);
    }

    const float speedMul = (speedPreset == 0) ? 0.6f : ((speedPreset == 2) ? 1.55f : 1.0f);

    // Erase previous DVD bounding box across whichever 1-2 orbs it touched
    int po1 = (isVertical ? m_prevY : m_prevX) / kOrbW;
    int po2 = (isVertical ? (m_prevY + kLogoH) : (m_prevX + kLogoW)) / kOrbW;
    for (int o = max(0, po1); o <= min(NUM_SCREENS - 1, po2); o++) {
        manager.selectScreen(o);
        int16_t ex = isVertical ? m_prevX : (m_prevX - o * kOrbW);
        int16_t ey = isVertical ? (m_prevY - o * kOrbW) : m_prevY;
        manager.fillRect(ex - 2, ey - 2, kLogoW + 4, kLogoH + 4, TFT_BLACK);
    }

    // Move and bounce
    m_x += m_vx * speedMul;
    m_y += m_vy * speedMul;
    bool bounced = false;
    if (m_x <= minX) {
        m_x = minX;
        m_vx = fabsf(m_vx);
        bounced = true;
    } else if (m_x >= maxX) {
        m_x = maxX;
        m_vx = -fabsf(m_vx);
        bounced = true;
    }
    if (m_y <= minY) {
        m_y = minY;
        m_vy = fabsf(m_vy);
        bounced = true;
    } else if (m_y >= maxY) {
        m_y = maxY;
        m_vy = -fabsf(m_vy);
        bounced = true;
    }
    if (bounced) {
        m_hue = fmodf(m_hue + 67.0f + randFloat(0.0f, 40.0f), 360.0f);
    }

    int16_t curX = static_cast<int16_t>(m_x);
    int16_t curY = static_cast<int16_t>(m_y);
    uint16_t col = hsv565(manager, m_hue, 0.92f, 1.0f);
    uint16_t accent = hsv565(manager, m_hue + 20.0f, 0.55f, 1.0f);

    int o1 = (isVertical ? curY : curX) / kOrbW;
    int o2 = (isVertical ? (curY + kLogoH) : (curX + kLogoW)) / kOrbW;
    for (int o = max(0, o1); o <= min(NUM_SCREENS - 1, o2); o++) {
        int16_t lx = isVertical ? curX : (curX - o * kOrbW);
        int16_t ly = isVertical ? (curY - o * kOrbW) : curY;
        manager.selectScreen(o);
        manager.setLegacyTextFont(2);
        manager.setLegacyTextSize(2);
        manager.setLegacyTextColor(col, TFT_BLACK, true);
        manager.setLegacyTextDatum(MC_DATUM);
        manager.drawLegacyString("DVD", lx + kLogoW / 2, ly + 14);
        manager.fillRect(lx + 4, ly + 30, kLogoW - 8, 7, col);
        manager.fillRect(lx + 10, ly + 28, kLogoW - 20, 11, col);
        manager.fillRect(lx + kLogoW / 2 - 8, ly + 32, 16, 3, TFT_BLACK);
        manager.drawRect(lx + 2, ly + 1, kLogoW - 4, kLogoH - 2, accent);
    }

    m_prevX = curX;
    m_prevY = curY;
}
