#ifndef AMBIENT_WIDGET_H
#define AMBIENT_WIDGET_H

#include "DigitalRainAnimation.hpp"
#include "Widget.h"
#include "config_helper.h"
#include "visualizers/AsteroidsVisualizer.h"
#include "visualizers/AuroraVisualizer.h"
#include "visualizers/BreathingVisualizer.h"
#include "visualizers/DvdVisualizer.h"
#include "visualizers/EmbersVisualizer.h"
#include "visualizers/OrreryVisualizer.h"
#include "visualizers/PongVisualizer.h"
#include "visualizers/RadarVisualizer.h"
#include "visualizers/StarfieldVisualizer.h"
#include <TFT_eSPI.h>

class AmbientWidget : public Widget {
public:
    enum VisualizerMode : int {
        VIS_MATRIX = 0,
        VIS_EMBERS = 1,
        VIS_AURORA = 2,
        VIS_STARFIELD = 3,
        VIS_BREATHING = 4,
        VIS_PONG = 5,
        VIS_DVD = 6,
        VIS_ORRERY = 7,
        VIS_RADAR = 8,
        VIS_ASTEROIDS = 9,
        VIS_CYCLE = 10,
        VIS_EFFECT_COUNT = 10,
        VIS_COUNT = 11
    };

    AmbientWidget(ScreenManager &manager, ConfigManager &config);
    void setup() override;
    void update(bool force) override;
    void draw(bool force) override;
    String getName() override;

private:
    void selectMode(int mode, bool showBanner);
    void cycleSpeed();

    DigitalRainAnimation matrix_effect;
    EmbersVisualizer m_embers;
    AuroraVisualizer m_aurora;
    StarfieldVisualizer m_starfield;
    BreathingVisualizer m_breathing;
    PongVisualizer m_pong;
    DvdVisualizer m_dvd;
    OrreryVisualizer m_orrery;
    RadarVisualizer m_radar;
    AsteroidsVisualizer m_asteroids;

    int m_mode = VIS_MATRIX;
    int m_cycleEffect = VIS_MATRIX;
    unsigned long m_cycleSwitchMs = 0;
    int m_speedPreset = 1; // 0 = Slow, 1 = Normal, 2 = Fast
    bool m_isVertical = false;
    bool m_modeNeedsReset = true;
    unsigned long m_lastFrameMs = 0;

    bool m_bigFont = false;
    int m_textColor = 0x001F;
    int m_headTextColor = 0x07FF;
    int m_lineMin = 3;
    int m_lineMax = 15;
    int m_speedMin = 3;
    int m_speedMax = 15;
    int m_updateInterval = 100;
};

#endif // AMBIENT_WIDGET_H
