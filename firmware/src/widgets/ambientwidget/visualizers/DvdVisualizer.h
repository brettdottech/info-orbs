#ifndef DVD_VISUALIZER_H
#define DVD_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class DvdVisualizer {
public:
    void draw(ScreenManager &manager, bool reset, int speedPreset, bool isVertical);

private:
    // 5-Orb DVD Bounce state (virtual 1200x240 or 240x1200 arena)
    float m_x = 560.0f;
    float m_y = 100.0f;
    float m_vx = 6.5f;
    float m_vy = 3.6f;
    int16_t m_prevX = 560;
    int16_t m_prevY = 100;
    float m_hue = 200.0f;
};

#endif // DVD_VISUALIZER_H
