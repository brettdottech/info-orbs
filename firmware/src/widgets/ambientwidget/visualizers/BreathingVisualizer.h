#ifndef BREATHING_VISUALIZER_H
#define BREATHING_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class BreathingVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int RING_COUNT = 4;

    int16_t m_prevR[NUM_SCREENS][RING_COUNT] = {};
    float m_phase = 0.0f;
    uint8_t m_orbCursor = 0;
};

#endif // BREATHING_VISUALIZER_H
