#ifndef ASTEROIDS_VISUALIZER_H
#define ASTEROIDS_VISUALIZER_H

#include "ScreenManager.h"
#include "config_helper.h"
#include <Arduino.h>

class AsteroidsVisualizer {
public:
    void init();
    void draw(ScreenManager &manager, bool reset, int speedPreset);

private:
    static constexpr int ROCK_COUNT = 7;
    static constexpr int BG_STAR_COUNT = 16;
    static constexpr int16_t PLANET_R = 30;

    struct Rock {
        float x;
        float y;
        float vx;
        float vy;
        uint8_t r;
        int16_t prevX;
        int16_t prevY;
        bool hasPrev;
    };

    struct BgStar {
        int16_t x;
        int16_t y;
        float phase;
    };

    void drawPlanet(ScreenManager &manager, int orb);
    void respawnRock(Rock &rk);

    Rock m_rocks[NUM_SCREENS][ROCK_COUNT];
    BgStar m_stars[NUM_SCREENS][BG_STAR_COUNT];
    float m_twinklePhase = 0.0f;
    uint8_t m_orbCursor = 0;
};

#endif // ASTEROIDS_VISUALIZER_H
