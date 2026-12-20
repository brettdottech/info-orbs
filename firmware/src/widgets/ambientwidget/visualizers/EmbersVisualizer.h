#ifndef EMBERS_VISUALIZER_H
#define EMBERS_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class EmbersVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int EMBER_COUNT = 20;

    struct Ember {
        float x;
        float y;
        float vy;
        float driftPhase;
        float life;
        int16_t prevX;
        int16_t prevY;
        uint8_t prevR;
    };

    Ember m_embers[NUM_SCREENS][EMBER_COUNT];
    float m_phase = 0.0f;
    uint8_t m_orbCursor = 0;
};

#endif // EMBERS_VISUALIZER_H
