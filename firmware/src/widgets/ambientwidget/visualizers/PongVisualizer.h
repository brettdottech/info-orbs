#ifndef PONG_VISUALIZER_H
#define PONG_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class PongVisualizer {
public:
    void draw(ScreenManager &manager, bool reset, int speedPreset, bool isVertical);

private:
    void drawCenterDecor(ScreenManager &manager, bool isVertical);

    // 5-Orb Pong state (virtual 1200x240 arena)
    float m_bx = 600.0f;
    float m_by = 120.0f;
    float m_vx = 9.0f;
    float m_vy = 4.2f;
    int16_t m_prevBx = 600;
    int16_t m_prevBy = 120;
    float m_padL = 120.0f;
    float m_padR = 120.0f;
    int16_t m_prevPadL = 120;
    int16_t m_prevPadR = 120;
    uint8_t m_scoreL = 0;
    uint8_t m_scoreR = 0;
    float m_aimErrL = 0.0f;
    float m_aimErrR = 0.0f;
    uint8_t m_rally = 0;
    uint8_t m_servePause = 0;
};

#endif // PONG_VISUALIZER_H
