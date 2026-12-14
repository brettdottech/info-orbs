#ifndef ORRERY_VISUALIZER_H
#define ORRERY_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class OrreryVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int PLANET_COUNT = 4;

    struct Planet {
        float angle;
        float speed;
        int16_t orbitR;
        uint8_t radius;
        float hue;
        int16_t prevX;
        int16_t prevY;
        bool hasPrev;
    };

    Planet m_planets[NUM_SCREENS][PLANET_COUNT];
    uint8_t m_orbCursor = 0;
};

#endif // ORRERY_VISUALIZER_H
