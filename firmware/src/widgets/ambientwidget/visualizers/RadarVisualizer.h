#ifndef RADAR_VISUALIZER_H
#define RADAR_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class RadarVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int BLIP_COUNT = 4;

    struct Blip {
        float angle;
        int16_t dist;
        int16_t x;
        int16_t y;
        float brightness;
    };

    void drawGrid(ScreenManager &manager);

    float m_angle[NUM_SCREENS] = {};
    int16_t m_prevEndX[NUM_SCREENS][3] = {};
    int16_t m_prevEndY[NUM_SCREENS][3] = {};
    bool m_hasPrev[NUM_SCREENS] = {};
    Blip m_blips[NUM_SCREENS][BLIP_COUNT];
    uint8_t m_orbCursor = 0;
};

#endif // RADAR_VISUALIZER_H
