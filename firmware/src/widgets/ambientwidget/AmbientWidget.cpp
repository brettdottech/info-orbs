#include "AmbientWidget.h"
#include "AmbientTranslations.h"
#include "visualizers/AmbientCommon.h"
#include <ArduinoLog.h>

AmbientWidget::AmbientWidget(ScreenManager &manager, ConfigManager &config) : Widget(manager, config) {
    m_enabled = (INCLUDE_AMBIENT == WIDGET_ON);
    m_config.addConfigBool("Ambient Visualizers", "mtxEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigComboBox("Ambient Visualizers", "mtxMode", &m_mode, t_ambientModes, t_ambientMode, false);
    m_config.addConfigBool("Ambient Visualizers", "mtxBigFont", &m_bigFont, t_ambientBigFont, false);
    m_config.addConfigColor("Ambient Visualizers", "mtxTextColor", &m_textColor, t_ambientTextColor, false);
    m_config.addConfigColor("Ambient Visualizers", "mtxHeadTxColor", &m_headTextColor, t_ambientHeadTextColor, false);
    m_config.addConfigInt("Ambient Visualizers", "mtxLineMin", &m_lineMin, t_ambientLineMin, true);
    m_config.addConfigInt("Ambient Visualizers", "mtxLineMax", &m_lineMax, t_ambientLineMax, true);
    m_config.addConfigInt("Ambient Visualizers", "mtxSpeedMin", &m_speedMin, t_ambientSpeedMin, true);
    m_config.addConfigInt("Ambient Visualizers", "mtxSpeedMax", &m_speedMax, t_ambientSpeedMax, true);
    m_config.addConfigInt("Ambient Visualizers", "mtxUpdateInt", &m_updateInterval, t_ambientUpdateInterval, true);

    m_config.setLiveUpdatable("Ambient Visualizers", "mtxMode");
    m_config.addOnChangeCallback("Ambient Visualizers", [this](const char *, const char *varName) {
        if (strcmp(varName, "mtxMode") == 0) {
            m_mode = constrain(m_mode, 0, VIS_COUNT - 1);
            m_modeNeedsReset = true;
            requestDraw();
        }
    });

    addButtonAction(BUTTON_OK, BTN_SHORT, "Next Visualizer", [this]() {
        selectMode((m_mode + 1) % VIS_COUNT, true);
    });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Cycle Speed", [this]() {
        cycleSpeed();
    });
}

void AmbientWidget::setup() {
    m_mode = constrain(m_mode, 0, VIS_COUNT - 1);

    ConfigManager *cm = ConfigManager::getInstance();
    int orbRot = cm->getConfigInt("orbRotation", ORB_ROTATION);
    m_isVertical = (orbRot == 1 || orbRot == 3);
    bool l_bigFont = cm->getConfigBool("mtxBigFont", false);
    if (l_bigFont) {
        matrix_effect.init(&m_manager, true, false);
    } else {
        matrix_effect.init(&m_manager);
    }

    matrix_effect.setup(m_lineMin, m_lineMax, m_speedMin, m_speedMax, m_updateInterval);

    int R = ((m_textColor >> 11) & 0x1F) * 255 / 31;
    int G = ((m_textColor >> 5) & 0x3F) * 255 / 63;
    int B = (m_textColor & 0x1F) * 255 / 31;
    matrix_effect.setTextColor(R, G, B);

    R = ((m_headTextColor >> 11) & 0x1F) * 255 / 31;
    G = ((m_headTextColor >> 5) & 0x3F) * 255 / 63;
    B = (m_headTextColor & 0x1F) * 255 / 31;
    matrix_effect.setHeadCharColor(R, G, B);

    m_embers.init();
    m_aurora.init();
    m_starfield.init();
    m_breathing.init();
    m_orrery.init();
    m_radar.init();
    m_asteroids.init();
    m_cycleEffect = VIS_MATRIX;
    m_cycleSwitchMs = millis();
    m_modeNeedsReset = true;
}

void AmbientWidget::update(bool force) {
}

void AmbientWidget::selectMode(int mode, bool showBanner) {
    m_mode = constrain(mode, 0, VIS_COUNT - 1);
    m_modeNeedsReset = true;
    m_cycleSwitchMs = millis();
    Log.infoln("Ambient visualizer -> %s", i18n(t_ambientModes, m_mode));

    if (showBanner) {
        m_manager.clearAllScreens();
        m_manager.selectScreen(2);
        m_manager.setFont(DEFAULT_FONT);
        m_manager.setFontColor(TFT_CYAN, TFT_BLACK);
        m_manager.drawFittedString(i18n(t_ambientModes, m_mode), AmbientCommon::kOrbCx, AmbientCommon::kOrbCy, 190, 26, Align::MiddleCenter);
        delay(550);
    }
    requestDraw();
}

void AmbientWidget::cycleSpeed() {
    m_speedPreset = (m_speedPreset + 1) % 3;
    static const char *const kSpeedLabels[3] = {"Slow", "Normal", "Fast"};
    Log.infoln("Ambient speed -> %s", kSpeedLabels[m_speedPreset]);
    if (m_mode == VIS_MATRIX) {
        int interval = (m_speedPreset == 0) ? 140 : ((m_speedPreset == 1) ? m_updateInterval : 55);
        matrix_effect.setup(m_lineMin, m_lineMax, m_speedMin, m_speedMax, interval);
    }
}

void AmbientWidget::draw(bool force) {
    bool doReset = force || m_modeNeedsReset;
    m_modeNeedsReset = false;

    unsigned long now = millis();
    int activeMode = m_mode;
    if (m_mode == VIS_CYCLE) {
        unsigned long cyclePeriodMs = (m_speedPreset == 0) ? 45000UL : ((m_speedPreset == 2) ? 18000UL : 30000UL);
        if (doReset) {
            m_cycleSwitchMs = now;
        } else if (now - m_cycleSwitchMs >= cyclePeriodMs) {
            m_cycleEffect = (m_cycleEffect + 1) % VIS_EFFECT_COUNT;
            m_cycleSwitchMs = now;
            doReset = true;
            Log.infoln("Ambient Auto-Cycle -> %s", i18n(t_ambientModes, m_cycleEffect));
        }
        activeMode = m_cycleEffect;
    }

    if (activeMode == VIS_MATRIX) {
        if (doReset) {
            m_manager.clearAllScreens();
        }
        m_manager.selectAllScreens();
        matrix_effect.loop();
        return;
    }

    unsigned long minFrameMs = (activeMode == VIS_STARFIELD) ? 6UL
                                                             : ((activeMode == VIS_PONG || activeMode == VIS_DVD) ? 24UL : 14UL);
    if (!doReset && (now - m_lastFrameMs < minFrameMs)) {
        return;
    }
    m_lastFrameMs = now;

    switch (activeMode) {
    case VIS_EMBERS:
        m_embers.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_AURORA:
        m_aurora.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_STARFIELD:
        m_starfield.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_BREATHING:
        m_breathing.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_PONG:
        m_pong.draw(m_manager, doReset, m_speedPreset, m_isVertical);
        break;
    case VIS_DVD:
        m_dvd.draw(m_manager, doReset, m_speedPreset, m_isVertical);
        break;
    case VIS_ORRERY:
        m_orrery.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_RADAR:
        m_radar.draw(m_manager, doReset, m_speedPreset);
        break;
    case VIS_ASTEROIDS:
        m_asteroids.draw(m_manager, doReset, m_speedPreset);
        break;
    default:
        m_manager.selectAllScreens();
        matrix_effect.loop();
        break;
    }
}

String AmbientWidget::getName() {
    return "Ambient";
}
