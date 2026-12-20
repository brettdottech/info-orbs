#ifndef TIMERWIDGET_H
#define TIMERWIDGET_H

#include "Widget.h"
#include "config_helper.h"

#ifndef TIMER_WORK_MINUTES
    #define TIMER_WORK_MINUTES 25
#endif
#ifndef TIMER_SHORT_BREAK_MINUTES
    #define TIMER_SHORT_BREAK_MINUTES 5
#endif
#ifndef TIMER_LONG_BREAK_MINUTES
    #define TIMER_LONG_BREAK_MINUTES 15
#endif
#ifndef TIMER_SESSIONS_BEFORE_LONG
    #define TIMER_SESSIONS_BEFORE_LONG 4
#endif
#ifndef TIMER_AUTO_NEXT
    #define TIMER_AUTO_NEXT false
#endif

#ifndef TIMER_UPDATE_DELAY
    #define TIMER_UPDATE_DELAY TimeFrequency::OneHundredMilliseconds
#endif
#ifndef TIMER_DRAW_DELAY
    #define TIMER_DRAW_DELAY TimeFrequency::OneHundredMilliseconds
#endif

class TimerWidget : public Widget {
public:
    TimerWidget(ScreenManager &manager, ConfigManager &config);
    void setup() override;
    void update(bool force = false) override;
    void draw(bool force = false) override;
    bool isItTimeToDraw() override;
    const char *getButtonLabel(uint8_t buttonId, ButtonState state) const override;
    String getName() override;

private:
    enum class Phase : uint8_t {
        WORK = 0,
        SHORT_BREAK = 1,
        LONG_BREAK = 2
    };

    enum class State : uint8_t {
        READY = 0,
        RUNNING = 1,
        PAUSED = 2,
        DONE = 3
    };

    void toggleStartPause();
    void cyclePhase();
    void resetCurrentPhase();
    void adjustMinutes(int deltaMinutes);
    void advanceToNextPhase(bool autoStart);

    uint32_t getPhaseDurationMs(Phase phase) const;
    uint16_t getPhaseAccentColor() const;
    const char *getPhaseLabel() const;

    void drawDigitOrb(int orbIndex, char digit, bool flashHighlight);
    void drawCenterOrb(bool fullRedraw);
    void markAllDirty();

    // Config settings
    int m_workMinutes = TIMER_WORK_MINUTES;
    int m_shortBreakMinutes = TIMER_SHORT_BREAK_MINUTES;
    int m_longBreakMinutes = TIMER_LONG_BREAK_MINUTES;
    int m_sessionsBeforeLong = TIMER_SESSIONS_BEFORE_LONG;
    bool m_autoNext = TIMER_AUTO_NEXT;

    // Runtime timer state
    bool m_initialized = false;
    Phase m_phase = Phase::WORK;
    State m_state = State::READY;
    uint32_t m_totalMs = static_cast<uint32_t>(TIMER_WORK_MINUTES) * 60000UL;
    uint32_t m_remainingMs = static_cast<uint32_t>(TIMER_WORK_MINUTES) * 60000UL;
    unsigned long m_lastTickMillis = 0;
    unsigned long m_doneMillis = 0;
    uint8_t m_completedSessions = 0;

    // Visual diff tracking
    uint8_t m_dirtyOrbs = 0;
    bool m_centerFullRedraw = true;
    char m_lastDigits[4] = {'\0', '\0', '\0', '\0'};
    int m_lastRingDeg = -1;
    bool m_lastColonOn = false;
    bool m_lastFlashOn = false;
    State m_lastDrawnState = State::READY;
    Phase m_lastDrawnPhase = Phase::WORK;
    uint8_t m_lastDrawnSessions = 255;
};

#endif // TIMERWIDGET_H
