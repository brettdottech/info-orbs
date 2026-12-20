#ifndef AURORA_VISUALIZER_H
#define AURORA_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class AuroraVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int AURORA_COLS = 10;

    int16_t m_prevY[NUM_SCREENS][AURORA_COLS] = {};
    int16_t m_prevH[NUM_SCREENS][AURORA_COLS] = {};
    float m_phase = 0.0f;
    uint8_t m_orbCursor = 0;
};

#endif // AURORA_VISUALIZER_H
