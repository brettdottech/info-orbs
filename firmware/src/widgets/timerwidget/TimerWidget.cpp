#include "TimerWidget.h"
#include "TimerTranslations.h"
#include <ArduinoLog.h>
#include <cmath>

namespace {
    constexpr uint8_t ALL_ORBS_MASK = 0x1F;
    constexpr unsigned long DONE_AUTO_ADVANCE_MS = 5000UL;
    constexpr int ORB_CENTRE = 120;
    constexpr int DIGIT_ORBS[4] = {0, 1, 3, 4};

    int clampInt(int value, int minVal, int maxVal) {
        if (value < minVal) {
            return minVal;
        }
        if (value > maxVal) {
            return maxVal;
        }
        return value;
    }
} // namespace

TimerWidget::TimerWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config) {
    addDrawRefreshFrequency(TIMER_DRAW_DELAY);
    addUpdateRefreshFrequency(TIMER_UPDATE_DELAY);

    m_enabled = (INCLUDE_TIMER == WIDGET_ON);

    m_config.addConfigBool("TimerWidget", "timerEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigInt("TimerWidget", "timerWorkMin", &m_workMinutes, t_timerWorkMin, false);
    m_config.addConfigInt("TimerWidget", "timerShortMin", &m_shortBreakMinutes, t_timerShortMin, false);
    m_config.addConfigInt("TimerWidget", "timerLongMin", &m_longBreakMinutes, t_timerLongMin, false);
    m_config.addConfigInt("TimerWidget", "timerSessions", &m_sessionsBeforeLong, t_timerSessions, true);
    m_config.addConfigBool("TimerWidget", "timerAutoNext", &m_autoNext, t_timerAutoNext, true);

    addButtonAction(BUTTON_OK, BTN_SHORT, "Start / Pause", [this]() { toggleStartPause(); });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Switch Phase", [this]() { cyclePhase(); });
    addButtonAction(BUTTON_OK, BTN_LONG, "Reset", [this]() { resetCurrentPhase(); });
    addButtonAction(BUTTON_LEFT, BTN_MEDIUM, "-1 Min", [this]() { adjustMinutes(-1); });
    addButtonAction(BUTTON_RIGHT, BTN_MEDIUM, "+1 Min", [this]() { adjustMinutes(1); });

    Log.infoln("TimerWidget initialized");
}

void TimerWidget::setup() {
    m_workMinutes = clampInt(m_workMinutes, 1, 99);
    m_shortBreakMinutes = clampInt(m_shortBreakMinutes, 1, 60);
    m_longBreakMinutes = clampInt(m_longBreakMinutes, 1, 60);
    m_sessionsBeforeLong = clampInt(m_sessionsBeforeLong, 1, 8);

    if (!m_initialized) {
        m_initialized = true;
        m_phase = Phase::WORK;
        m_state = State::READY;
        m_completedSessions = 0;
        m_totalMs = getPhaseDurationMs(m_phase);
        m_remainingMs = m_totalMs;
        m_lastTickMillis = millis();
    }
    markAllDirty();
}

void TimerWidget::update(bool force) {
    (void) force;
    unsigned long now = millis();

    if (m_state == State::RUNNING) {
        unsigned long elapsed = now - m_lastTickMillis;
        m_lastTickMillis = now;
        if (elapsed >= m_remainingMs) {
            m_remainingMs = 0;
            m_state = State::DONE;
            m_doneMillis = now;
            if (m_phase == Phase::WORK) {
                m_completedSessions++;
            }
            Log.infoln("TimerWidget phase '%s' completed (sessions=%u/%d)",
                       getPhaseLabel(), m_completedSessions, m_sessionsBeforeLong);
            markAllDirty();
        } else {
            m_remainingMs -= elapsed;
        }
    } else if (m_state == State::DONE && m_autoNext) {
        if (now - m_doneMillis >= DONE_AUTO_ADVANCE_MS) {
            advanceToNextPhase(true);
        }
    }
}

bool TimerWidget::isItTimeToDraw() {
    if (m_dirtyOrbs != 0) {
        return true;
    }
    return Widget::isItTimeToDraw();
}

void TimerWidget::draw(bool force) {
    // Keep countdown accurate even right after returning from another widget
    if (m_state == State::RUNNING) {
        update(false);
    }

    if (force) {
        markAllDirty();
    }

    // Compute displayed MM:SS (ceiling seconds while > 0 so 25:00 -> 24:59 feels crisp)
    uint32_t displaySecs = (m_remainingMs + 999UL) / 1000UL;
    if (displaySecs > 5999UL) {
        displaySecs = 5999UL; // clamp to 99:59
    }
    uint32_t mins = displaySecs / 60UL;
    uint32_t secs = displaySecs % 60UL;

    char digits[4] = {
        static_cast<char>('0' + (mins / 10UL) % 10UL),
        static_cast<char>('0' + (mins % 10UL)),
        static_cast<char>('0' + (secs / 10UL)),
        static_cast<char>('0' + (secs % 10UL)),
    };

    bool flashOn = (m_state == State::DONE) && (((millis() - m_doneMillis) / 500UL) % 2UL == 0UL);
    bool colonOn = (m_state == State::RUNNING) ? (((millis() / 500UL) % 2UL) == 0UL) : true;
    int ringDeg = (m_totalMs > 0)
                      ? static_cast<int>((static_cast<uint64_t>(m_remainingMs) * 360ULL) / m_totalMs)
                      : 0;
    if (ringDeg < 0) {
        ringDeg = 0;
    } else if (ringDeg > 360) {
        ringDeg = 360;
    }

    // Detect state/flash changes that require redrawing all orbs
    bool stateChanged = (m_state != m_lastDrawnState) || (m_phase != m_lastDrawnPhase);
    bool flashChanged = (m_state == State::DONE) && (flashOn != m_lastFlashOn);
    if (stateChanged || flashChanged) {
        m_dirtyOrbs = ALL_ORBS_MASK;
        m_centerFullRedraw = true;
        m_lastDrawnState = m_state;
        m_lastDrawnPhase = m_phase;
        m_lastFlashOn = flashOn;
    } else {
        for (int i = 0; i < 4; i++) {
            if (digits[i] != m_lastDigits[i]) {
                m_dirtyOrbs |= static_cast<uint8_t>(1U << DIGIT_ORBS[i]);
            }
        }
        if (ringDeg != m_lastRingDeg ||
            (m_state == State::RUNNING && colonOn != m_lastColonOn) ||
            m_completedSessions != m_lastDrawnSessions) {
            if (m_completedSessions != m_lastDrawnSessions) {
                m_centerFullRedraw = true;
            }
            m_dirtyOrbs |= static_cast<uint8_t>(1U << 2);
        }
    }

    if (m_dirtyOrbs == 0) {
        return;
    }

    // Draw 1 dirty orb per loop iteration when multiple are queued (keeps buttons/WebPortal snappy)
    for (int orb = 0; orb < NUM_SCREENS; orb++) {
        uint8_t bit = static_cast<uint8_t>(1U << orb);
        if ((m_dirtyOrbs & bit) == 0) {
            continue;
        }
        m_dirtyOrbs &= static_cast<uint8_t>(~bit);

        if (orb == 2) {
            bool fullCenter = m_centerFullRedraw || m_lastRingDeg < 0;
            drawCenterOrb(fullCenter);
            m_centerFullRedraw = false;
            m_lastRingDeg = ringDeg;
            m_lastColonOn = colonOn;
            m_lastDrawnSessions = m_completedSessions;
        } else {
            int digitIdx = (orb < 2) ? orb : (orb - 1);
            drawDigitOrb(orb, digits[digitIdx], flashOn);
            m_lastDigits[digitIdx] = digits[digitIdx];
        }
        break;
    }
}

void TimerWidget::drawDigitOrb(int orbIndex, char digit, bool flashHighlight) {
    m_manager.selectScreen(orbIndex);
    m_manager.fillScreen(TFT_BLACK);

    uint16_t trackColor = m_manager.color565(34, 38, 46);
    uint16_t accent = getPhaseAccentColor();
    uint16_t ringColor = flashHighlight ? accent : trackColor;
    uint16_t digitColor = TFT_WHITE;

    if (m_state == State::PAUSED) {
        digitColor = m_manager.color565(255, 196, 64);
        ringColor = m_manager.color565(90, 68, 20);
    } else if (m_state == State::DONE) {
        digitColor = flashHighlight ? accent : m_manager.color565(180, 185, 195);
    }

    m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 113, 0, 360, ringColor, TFT_BLACK, false);

    m_manager.setFont(DEFAULT_FONT);
    m_manager.setFontColor(digitColor, TFT_BLACK);
    m_manager.drawFittedString(String(digit), ORB_CENTRE, ORB_CENTRE, 148, 140, Align::MiddleCenter);
}

void TimerWidget::drawCenterOrb(bool fullRedraw) {
    m_manager.selectScreen(2);

    uint16_t trackColor = m_manager.color565(34, 38, 46);
    uint16_t mutedColor = m_manager.color565(140, 146, 160);
    uint16_t accent = getPhaseAccentColor();
    if (m_state == State::PAUSED) {
        accent = m_manager.color565(255, 180, 0);
    }

    bool flashOn = (m_state == State::DONE) && (((millis() - m_doneMillis) / 500UL) % 2UL == 0UL);
    bool colonOn = (m_state == State::RUNNING) ? (((millis() / 500UL) % 2UL) == 0UL) : true;
    int ringDeg = (m_totalMs > 0)
                      ? static_cast<int>((static_cast<uint64_t>(m_remainingMs) * 360ULL) / m_totalMs)
                      : 0;

    if (fullRedraw) {
        m_manager.fillScreen(TFT_BLACK);
    }

    // 1. Outer progress ring (12 o'clock = 180 deg, clockwise) with rounded leading edge
    // Only redraw the ring on full redraw or when ringDeg actually changed (never on colon blink!)
    bool ringChanged = fullRedraw || (ringDeg != m_lastRingDeg);
    if (ringChanged) {
        auto drawArcCap = [&](uint32_t tftDeg, uint16_t col) {
            float rad = static_cast<float>(tftDeg % 360U) * 0.0174532925f;
            int16_t capX = ORB_CENTRE - static_cast<int16_t>(roundf(sinf(rad) * 112.0f));
            int16_t capY = ORB_CENTRE + static_cast<int16_t>(roundf(cosf(rad) * 112.0f));
            m_manager.fillCircle(capX, capY, 5, col);
        };

        if (m_state == State::DONE) {
            m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 107, 0, 360,
                                    flashOn ? accent : trackColor, TFT_BLACK, false);
        } else if (!fullRedraw && m_lastRingDeg > ringDeg && m_lastRingDeg <= 360 && ringDeg > 0) {
            // Incremental drain: erase old rounded tip + newly-elapsed sliver in trackColor — zero flicker!
            uint32_t eraseStart = (180U + static_cast<uint32_t>(ringDeg)) % 360U;
            uint32_t eraseEnd = (180U + min<uint32_t>(360U, static_cast<uint32_t>(m_lastRingDeg) + 4U)) % 360U;
            if (eraseStart != eraseEnd) {
                m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 107,
                                        eraseStart, eraseEnd, trackColor, TFT_BLACK, false);
            }
            // Stamp crisp rounded leading-edge cap at the new tip
            drawArcCap(180U + static_cast<uint32_t>(ringDeg), accent);
            drawArcCap(180U, accent);
        } else {
            m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 107, 0, 360, trackColor, TFT_BLACK, false);
            if (ringDeg >= 360) {
                m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 107, 0, 360, accent, TFT_BLACK, false);
            } else if (ringDeg > 0) {
                uint32_t startAngle = 180U;
                uint32_t endAngle = (180U + static_cast<uint32_t>(ringDeg)) % 360U;
                m_manager.drawSmoothArc(ORB_CENTRE, ORB_CENTRE, 117, 107, startAngle, endAngle, accent, TFT_BLACK, true);
            }
        }
    }

    m_manager.setFont(DEFAULT_FONT);

    // 2. Top phase title
    if (fullRedraw) {
        m_manager.setFontColor(accent, TFT_BLACK);
        m_manager.drawFittedString(getPhaseLabel(), ORB_CENTRE, 52, 130, 22, Align::MiddleCenter);
    }

    // 3. Center status icon / blinking colon
    if (m_state == State::RUNNING) {
        if (fullRedraw) {
            m_manager.fillRect(58, 76, 124, 72, TFT_BLACK);
        }
        uint16_t dotColor = colonOn ? accent : TFT_BLACK;
        m_manager.fillCircle(ORB_CENTRE, 98, 9, dotColor);
        m_manager.fillCircle(ORB_CENTRE, 130, 9, dotColor);
    } else if (fullRedraw) {
        m_manager.fillRect(58, 76, 124, 72, TFT_BLACK);
        if (m_state == State::READY) {
            // Crisp play triangle centered
            m_manager.fillTriangle(104, 86, 104, 140, 148, 113, accent);
        } else if (m_state == State::PAUSED) {
            // Two pause bars
            m_manager.fillRect(96, 86, 16, 52, accent);
            m_manager.fillRect(128, 86, 16, 52, accent);
        } else {
            m_manager.setFontColor(flashOn ? TFT_WHITE : accent, TFT_BLACK);
            m_manager.drawFittedString("DONE!", ORB_CENTRE, 113, 140, 36, Align::MiddleCenter);
        }
    }

    // 4. Status caption + session progress dots
    if (fullRedraw) {
        const char *statusText = "READY";
        if (m_state == State::RUNNING) {
            statusText = "RUNNING";
        } else if (m_state == State::PAUSED) {
            statusText = "PAUSED";
        } else if (m_state == State::DONE) {
            statusText = m_autoNext ? "NEXT..." : "TAP NEXT";
        }
        m_manager.setFontColor(mutedColor, TFT_BLACK);
        m_manager.drawFittedString(statusText, ORB_CENTRE, 162, 130, 16, Align::MiddleCenter);

        // Session dots (e.g., 4 dots for 4-pomodoro cycle)
        // Completed = solid coral, current active focus = bright bullseye ring, upcoming = dim outline
        int count = clampInt(m_sessionsBeforeLong, 1, 8);
        int spacing = (count <= 5) ? 22 : 15;
        int radius = (count <= 5) ? 5 : 4;
        int startX = ORB_CENTRE - ((count - 1) * spacing) / 2;
        int completedInCycle = m_completedSessions % count;
        if (m_phase == Phase::LONG_BREAK || (m_completedSessions > 0 && completedInCycle == 0)) {
            completedInCycle = count;
        }
        int activeIdx = (m_phase == Phase::WORK && m_state != State::DONE && completedInCycle < count)
                            ? completedInCycle
                            : -1;
        uint16_t workAccent = m_manager.color565(255, 82, 50);
        uint16_t dimDot = m_manager.color565(64, 70, 84);

        for (int i = 0; i < count; i++) {
            int cx = startX + i * spacing;
            if (i < completedInCycle) {
                m_manager.fillCircle(cx, 192, radius, workAccent);
            } else if (i == activeIdx) {
                m_manager.drawCircle(cx, 192, radius + 1, TFT_WHITE);
                m_manager.drawCircle(cx, 192, radius, accent);
                m_manager.fillCircle(cx, 192, 2, TFT_WHITE);
            } else {
                m_manager.drawCircle(cx, 192, radius, dimDot);
            }
        }
    }
}

void TimerWidget::toggleStartPause() {
    if (m_state == State::DONE) {
        advanceToNextPhase(true);
        return;
    }

    if (m_state == State::RUNNING) {
        update(false);
        m_state = State::PAUSED;
        Log.infoln("TimerWidget paused (%u s left)", static_cast<unsigned int>((m_remainingMs + 999UL) / 1000UL));
    } else {
        if (m_remainingMs == 0) {
            m_totalMs = getPhaseDurationMs(m_phase);
            m_remainingMs = m_totalMs;
        }
        m_state = State::RUNNING;
        m_lastTickMillis = millis();
        Log.infoln("TimerWidget started '%s' (%u s)", getPhaseLabel(),
                   static_cast<unsigned int>((m_remainingMs + 999UL) / 1000UL));
    }
    markAllDirty();
    requestDraw();
}

void TimerWidget::cyclePhase() {
    if (m_phase == Phase::WORK) {
        m_phase = Phase::SHORT_BREAK;
    } else if (m_phase == Phase::SHORT_BREAK) {
        m_phase = Phase::LONG_BREAK;
    } else {
        m_phase = Phase::WORK;
    }
    m_state = State::READY;
    m_totalMs = getPhaseDurationMs(m_phase);
    m_remainingMs = m_totalMs;
    Log.infoln("TimerWidget switched phase to '%s'", getPhaseLabel());
    markAllDirty();
    requestDraw();
}

void TimerWidget::resetCurrentPhase() {
    uint32_t defaultMs = getPhaseDurationMs(m_phase);
    if (m_state == State::READY && m_remainingMs == defaultMs) {
        m_completedSessions = 0;
        Log.infoln("TimerWidget session counter reset");
    }
    m_state = State::READY;
    m_totalMs = defaultMs;
    m_remainingMs = defaultMs;
    Log.infoln("TimerWidget reset '%s'", getPhaseLabel());
    markAllDirty();
    requestDraw();
}

void TimerWidget::adjustMinutes(int deltaMinutes) {
    if (m_state == State::DONE) {
        m_state = State::READY;
    }
    int64_t nextMs = static_cast<int64_t>(m_remainingMs) + static_cast<int64_t>(deltaMinutes) * 60000LL;
    if (nextMs < 60000LL) {
        nextMs = 60000LL; // 1 minute minimum
    } else if (nextMs > 5940000LL) {
        nextMs = 5940000LL; // 99 minutes maximum
    }
    m_remainingMs = static_cast<uint32_t>(nextMs);
    if (m_state == State::READY || m_remainingMs > m_totalMs) {
        m_totalMs = m_remainingMs;
    }
    m_lastTickMillis = millis();
    Log.infoln("TimerWidget adjusted by %d min -> %u s", deltaMinutes,
               static_cast<unsigned int>((m_remainingMs + 999UL) / 1000UL));
    markAllDirty();
    requestDraw();
}

void TimerWidget::advanceToNextPhase(bool autoStart) {
    if (m_phase == Phase::WORK) {
        int cycleLen = clampInt(m_sessionsBeforeLong, 1, 8);
        if (m_completedSessions > 0 && (m_completedSessions % cycleLen) == 0) {
            m_phase = Phase::LONG_BREAK;
        } else {
            m_phase = Phase::SHORT_BREAK;
        }
    } else {
        if (m_phase == Phase::LONG_BREAK) {
            m_completedSessions = 0;
        }
        m_phase = Phase::WORK;
    }
    m_totalMs = getPhaseDurationMs(m_phase);
    m_remainingMs = m_totalMs;
    m_state = autoStart ? State::RUNNING : State::READY;
    m_lastTickMillis = millis();
    Log.infoln("TimerWidget advanced to '%s' (running=%d)", getPhaseLabel(), autoStart ? 1 : 0);
    markAllDirty();
    requestDraw();
}

uint32_t TimerWidget::getPhaseDurationMs(Phase phase) const {
    switch (phase) {
    case Phase::SHORT_BREAK:
        return static_cast<uint32_t>(clampInt(m_shortBreakMinutes, 1, 60)) * 60000UL;
    case Phase::LONG_BREAK:
        return static_cast<uint32_t>(clampInt(m_longBreakMinutes, 1, 60)) * 60000UL;
    case Phase::WORK:
    default:
        return static_cast<uint32_t>(clampInt(m_workMinutes, 1, 99)) * 60000UL;
    }
}

uint16_t TimerWidget::getPhaseAccentColor() const {
    switch (m_phase) {
    case Phase::SHORT_BREAK:
        return m_manager.color565(32, 213, 115); // Mint / Emerald
    case Phase::LONG_BREAK:
        return m_manager.color565(56, 146, 255); // Sky Blue
    case Phase::WORK:
    default:
        return m_manager.color565(255, 82, 50); // Tomato Coral
    }
}

const char *TimerWidget::getPhaseLabel() const {
    switch (m_phase) {
    case Phase::SHORT_BREAK:
        return "BREAK";
    case Phase::LONG_BREAK:
        return "LONG BRK";
    case Phase::WORK:
    default:
        return "FOCUS";
    }
}

void TimerWidget::markAllDirty() {
    m_dirtyOrbs = ALL_ORBS_MASK;
    m_centerFullRedraw = true;
    for (int i = 0; i < 4; i++) {
        m_lastDigits[i] = '\0';
    }
    m_lastRingDeg = -1;
    m_lastDrawnSessions = 255;
}

const char *TimerWidget::getButtonLabel(uint8_t buttonId, ButtonState state) const {
    if (buttonId == BUTTON_OK && state == BTN_SHORT) {
        if (m_state == State::RUNNING) {
            return "Pause";
        }
        if (m_state == State::DONE) {
            return "Next Phase";
        }
        return "Start";
    }
    return Widget::getButtonLabel(buttonId, state);
}

String TimerWidget::getName() {
    return "Timer";
}
