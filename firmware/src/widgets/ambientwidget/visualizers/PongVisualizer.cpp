#include "PongVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void PongVisualizer::drawCenterDecor(ScreenManager &manager, bool isVertical) {
    manager.selectScreen(2);
    uint16_t netCol = manager.color565(45, 55, 70);
    uint16_t score0Col = manager.color565(64, 210, 255);
    uint16_t score4Col = manager.color565(255, 130, 80);
    manager.setLegacyTextFont(2);
    manager.setLegacyTextSize(2);
    manager.setLegacyTextDatum(MC_DATUM);
    if (isVertical) {
        for (int x = 26; x < 214; x += 16) {
            manager.fillRect(x, kOrbCy - 2, 8, 4, netCol);
        }
        manager.fillRect(kOrbCx - 30, kOrbCy - 52, 60, 32, TFT_BLACK);
        manager.setLegacyTextColor(score0Col, TFT_BLACK, true);
        manager.drawLegacyString(String(m_scoreL), kOrbCx, kOrbCy - 36);
        manager.fillRect(kOrbCx - 30, kOrbCy + 20, 60, 32, TFT_BLACK);
        manager.setLegacyTextColor(score4Col, TFT_BLACK, true);
        manager.drawLegacyString(String(m_scoreR), kOrbCx, kOrbCy + 36);
    } else {
        for (int y = 26; y < 214; y += 16) {
            manager.fillRect(kOrbCx - 2, y, 4, 8, netCol);
        }
        manager.fillRect(kOrbCx - 66, 26, 56, 32, TFT_BLACK);
        manager.setLegacyTextColor(score0Col, TFT_BLACK, true);
        manager.drawLegacyString(String(m_scoreL), kOrbCx - 38, 42);
        manager.fillRect(kOrbCx + 10, 26, 56, 32, TFT_BLACK);
        manager.setLegacyTextColor(score4Col, TFT_BLACK, true);
        manager.drawLegacyString(String(m_scoreR), kOrbCx + 38, 42);
    }
}

void PongVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset, bool isVertical) {
    // Long axis spans all 5 orbs (0..1200): X when horizontal, Y when vertical (orbRotation 90/270)
    constexpr float kLongLen = static_cast<float>(NUM_SCREENS * kOrbW); // 1200
    constexpr int16_t kWallMin = 28;
    constexpr int16_t kWallMax = 212;
    constexpr int16_t kBallR = 7;
    constexpr int16_t kPadThick = 10;
    constexpr int16_t kPadSpan = 52;
    constexpr int16_t kPad0Pos = 26; // on Orb 0 (left or top)
    constexpr int16_t kPad4Pos = 204; // on Orb 4 (right or bottom; global 960 + 204 = 1164)

    auto pickAimError = [&](uint8_t rally, float ballShortPos) -> float {
        // Chance of a realistic miss grows with rally length (average 2-4 volleys per point)
        uint32_t missChance = min<uint32_t>(55U, 14U + static_cast<uint32_t>(rally) * 9U);
        if ((esp_random() % 100U) < missChance) {
            // Miss toward the open side of the arena so clamping doesn't accidentally block the shot
            float dir = (ballShortPos < 120.0f) ? 1.0f : -1.0f;
            return dir * randFloat(40.0f, 56.0f);
        }
        return randFloat(-22.0f, 22.0f);
    };

    if (reset) {
        manager.clearAllScreens();
        // m_bx = long axis (0..1200), m_by = short axis (28..212)
        m_bx = kLongLen * 0.5f;
        m_by = 120.0f;
        m_vx = (esp_random() & 1U) ? 8.5f : -8.5f;
        m_vy = randFloat(-4.0f, 4.0f);
        if (fabsf(m_vy) < 1.8f) {
            m_vy = 2.6f;
        }
        m_prevBx = static_cast<int16_t>(m_bx);
        m_prevBy = static_cast<int16_t>(m_by);
        m_padL = 120.0f;
        m_padR = 120.0f;
        m_prevPadL = 120;
        m_prevPadR = 120;
        m_scoreL = 0;
        m_scoreR = 0;
        m_rally = 0;
        m_servePause = 0;
        m_aimErrL = pickAimError(0, m_by);
        m_aimErrR = pickAimError(0, m_by);
        drawCenterDecor(manager, isVertical);
    }

    const float speedMul = (speedPreset == 0) ? 0.6f : ((speedPreset == 2) ? 1.5f : 1.0f);

    // Draw/erase ball across whichever 1-2 orbs it overlaps along the long axis
    auto drawBallAt = [&](int16_t gLong, int16_t gShort, uint16_t col) {
        int o1 = (gLong - kBallR) / kOrbW;
        int o2 = (gLong + kBallR) / kOrbW;
        for (int o = max(0, o1); o <= min(NUM_SCREENS - 1, o2); o++) {
            manager.selectScreen(o);
            int16_t localLong = gLong - o * kOrbW;
            if (isVertical) {
                manager.fillCircle(gShort, localLong, kBallR, col);
            } else {
                manager.fillCircle(localLong, gShort, kBallR, col);
            }
        }
    };

    // Brief non-blocking pause after a point so the new score is clearly visible before serve
    if (m_servePause > 0) {
        m_servePause--;
        return;
    }

    drawBallAt(m_prevBx, m_prevBy, TFT_BLACK);

    if (m_prevBx >= 460 && m_prevBx <= 740) {
        drawCenterDecor(manager, isVertical);
    }

    // Advance ball along long axis (Bx) and short axis (By)
    m_bx += m_vx * speedMul;
    m_by += m_vy * speedMul;

    if (m_by - kBallR <= kWallMin) {
        m_by = kWallMin + kBallR;
        m_vy = fabsf(m_vy);
    } else if (m_by + kBallR >= kWallMax) {
        m_by = kWallMax - kBallR;
        m_vy = -fabsf(m_vy);
    }

    // Fallible AI paddle tracking: react once ball enters half + aim with per-shot offset
    float target0 = (m_vx < 0.0f && m_bx < 620.0f) ? (m_by + m_aimErrL) : 120.0f;
    float target4 = (m_vx > 0.0f && m_bx > 580.0f) ? (m_by + m_aimErrR) : 120.0f;
    float trackStep = 3.8f * speedMul;
    if (m_padL < target0 - 2.0f) {
        m_padL += min(trackStep, target0 - m_padL);
    } else if (m_padL > target0 + 2.0f) {
        m_padL -= min(trackStep, m_padL - target0);
    }
    if (m_padR < target4 - 2.0f) {
        m_padR += min(trackStep, target4 - m_padR);
    } else if (m_padR > target4 + 2.0f) {
        m_padR -= min(trackStep, m_padR - target4);
    }
    m_padL = constrain(m_padL, static_cast<float>(kWallMin + kPadSpan / 2), static_cast<float>(kWallMax - kPadSpan / 2));
    m_padR = constrain(m_padR, static_cast<float>(kWallMin + kPadSpan / 2), static_cast<float>(kWallMax - kPadSpan / 2));

    // Paddle collisions
    constexpr float kFace0 = static_cast<float>(kPad0Pos + kPadThick);
    constexpr float kFace4 = static_cast<float>(4 * kOrbW + kPad4Pos);
    bool scored = false;
    if (m_vx < 0.0f && m_bx - kBallR <= kFace0 && m_bx >= kPad0Pos - 4) {
        if (fabsf(m_by - m_padL) <= (kPadSpan * 0.5f + kBallR)) {
            m_bx = kFace0 + kBallR;
            m_rally++;
            float nextVx = min(13.5f, fabsf(m_vx) + 0.45f);
            m_vx = nextVx;
            m_vy = constrain((m_by - m_padL) * 0.16f + randFloat(-0.7f, 0.7f), -6.8f, 6.8f);
            m_aimErrR = pickAimError(m_rally, m_by);
        }
    } else if (m_vx > 0.0f && m_bx + kBallR >= kFace4 && m_bx <= kFace4 + kPadThick + 4) {
        if (fabsf(m_by - m_padR) <= (kPadSpan * 0.5f + kBallR)) {
            m_bx = kFace4 - kBallR;
            m_rally++;
            float nextVx = min(13.5f, fabsf(m_vx) + 0.45f);
            m_vx = -nextVx;
            m_vy = constrain((m_by - m_padR) * 0.16f + randFloat(-0.7f, 0.7f), -6.8f, 6.8f);
            m_aimErrL = pickAimError(m_rally, m_by);
        }
    }

    if (m_bx < 6.0f) {
        m_scoreR = (m_scoreR + 1) % 100;
        scored = true;
    } else if (m_bx > kLongLen - 6.0f) {
        m_scoreL = (m_scoreL + 1) % 100;
        scored = true;
    }

    if (scored) {
        m_bx = kLongLen * 0.5f;
        m_by = 120.0f;
        m_vx = (m_vx > 0.0f) ? -8.5f : 8.5f;
        m_vy = randFloat(-3.8f, 3.8f);
        if (fabsf(m_vy) < 1.5f) {
            m_vy = 2.4f;
        }
        m_rally = 0;
        m_aimErrL = pickAimError(0, m_by);
        m_aimErrR = pickAimError(0, m_by);
        m_servePause = 14;
        drawCenterDecor(manager, isVertical);
    }

    // Draw Orb 0 paddle (left when horizontal, top when vertical)
    int16_t cur0 = static_cast<int16_t>(m_padL);
    if (reset || cur0 != m_prevPadL || m_prevBx < 64) {
        manager.selectScreen(0);
        uint16_t pad0Col = manager.color565(64, 210, 255);
        if (isVertical) {
            manager.fillRect(m_prevPadL - kPadSpan / 2 - 1, kPad0Pos, kPadSpan + 2, kPadThick, TFT_BLACK);
            manager.fillRect(cur0 - kPadSpan / 2, kPad0Pos, kPadSpan, kPadThick, pad0Col);
        } else {
            manager.fillRect(kPad0Pos, m_prevPadL - kPadSpan / 2 - 1, kPadThick, kPadSpan + 2, TFT_BLACK);
            manager.fillRect(kPad0Pos, cur0 - kPadSpan / 2, kPadThick, kPadSpan, pad0Col);
        }
        m_prevPadL = cur0;
    }

    // Draw Orb 4 paddle (right when horizontal, bottom when vertical)
    int16_t cur4 = static_cast<int16_t>(m_padR);
    if (reset || cur4 != m_prevPadR || m_prevBx > static_cast<int16_t>(kLongLen) - 64) {
        manager.selectScreen(4);
        uint16_t pad4Col = manager.color565(255, 130, 80);
        if (isVertical) {
            manager.fillRect(m_prevPadR - kPadSpan / 2 - 1, kPad4Pos, kPadSpan + 2, kPadThick, TFT_BLACK);
            manager.fillRect(cur4 - kPadSpan / 2, kPad4Pos, kPadSpan, kPadThick, pad4Col);
        } else {
            manager.fillRect(kPad4Pos, m_prevPadR - kPadSpan / 2 - 1, kPadThick, kPadSpan + 2, TFT_BLACK);
            manager.fillRect(kPad4Pos, cur4 - kPadSpan / 2, kPadThick, kPadSpan, pad4Col);
        }
        m_prevPadR = cur4;
    }

    int16_t curBx = static_cast<int16_t>(m_bx);
    int16_t curBy = static_cast<int16_t>(m_by);
    if (!scored) {
        drawBallAt(curBx, curBy, manager.color565(245, 252, 255));
    }
    m_prevBx = curBx;
    m_prevBy = curBy;
}
