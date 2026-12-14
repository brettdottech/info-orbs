#ifndef STARFIELD_VISUALIZER_H
#define STARFIELD_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class StarfieldVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int STAR_COUNT = 28;

    struct Star {
        float x;
        float y;
        float z;
        int16_t prevX1;
        int16_t prevY1;
        int16_t prevX2;
        int16_t prevY2;
        bool hasPrev;
    };

    Star m_stars[NUM_SCREENS][STAR_COUNT];
    uint8_t m_orbCursor = 0;
};

#endif // STARFIELD_VISUALIZER_H
