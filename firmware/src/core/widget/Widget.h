#ifndef WIDGET_H
#define WIDGET_H

#include "Button.h"
#include "ConfigManager.h"
#include "ScreenManager.h"
#include "Translations.h" // include for use by all Widgets
#include "config_helper.h"
#include <functional>

class WidgetTimer;

class Widget {
public:
    Widget(ScreenManager &manager, ConfigManager &config);
    virtual ~Widget();
    virtual void setup() = 0;
    virtual void update(bool force = false) = 0;
    virtual void draw(bool force = false) = 0;
    virtual void buttonPressed(uint8_t buttonId, ButtonState state);
    virtual const char *getButtonLabel(uint8_t buttonId, ButtonState state) const;
    virtual String getName() = 0;

    WidgetTimer &addDrawRefreshFrequency(TimeFrequency frequency);
    WidgetTimer &addUpdateRefreshFrequency(TimeFrequency frequency);
    void resetTimer(WidgetTimer &timer);

    void setBusy(bool busy);
    bool isEnabled();
    void setEnabled(bool enabled) { m_enabled = enabled; }

    void requestDraw();
    void clearDrawRequest();

    virtual bool isItTimeToDraw();
    virtual bool isItTimeToUpdate();

    // New methods to get last trigger times
    unsigned long getLastDrawTime() const; // Time of last draw trigger
    unsigned long getLastUpdateTime() const; // Time of last update trigger

protected:
    static constexpr uint8_t MAX_BUTTON_ACTIONS = 8;
    struct ButtonAction {
        uint8_t buttonId = BUTTON_INVALID;
        ButtonState state = BTN_NOTHING;
        const char *label = nullptr;
        std::function<void()> action = nullptr;
    };
    void addButtonAction(uint8_t buttonId, ButtonState state, const char *label, std::function<void()> action);

    ScreenManager &m_manager;
    ConfigManager &m_config;
    bool m_enabled = false;

    WidgetTimer *m_drawTimer = nullptr;
    WidgetTimer *m_updateTimer = nullptr;
    bool m_drawRequested = false;
    ButtonAction m_buttonActions[MAX_BUTTON_ACTIONS];
    uint8_t m_buttonActionCount = 0;
};

class WidgetTimer {
public:
    WidgetTimer(uint32_t interval) : m_interval(interval), m_previousMillis(0) {}

    bool isDue() {
        unsigned long currentMillis = millis();
        if (currentMillis - m_previousMillis >= m_interval) {
            m_previousMillis = currentMillis;
            return true;
        }
        return false;
    }

    void reset() {
        m_previousMillis = millis();
    }

    uint32_t getInterval() const { return m_interval; }
    void setInterval(uint32_t interval) { m_interval = interval; }
    unsigned long getPreviousMillis() const { return m_previousMillis; }

private:
    uint32_t m_interval;
    unsigned long m_previousMillis;
};

#endif // WIDGET_H
