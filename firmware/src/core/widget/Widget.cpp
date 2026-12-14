#include "Widget.h"

Widget::Widget(ScreenManager &manager, ConfigManager &config)
    : m_manager(manager),
      m_config(config),
      m_drawTimer(nullptr),
      m_updateTimer(nullptr) {}

Widget::~Widget() {
    delete m_drawTimer;
    delete m_updateTimer;
}

void Widget::addButtonAction(uint8_t buttonId, ButtonState state, const char *label, std::function<void()> action) {
    for (uint8_t i = 0; i < m_buttonActionCount; i++) {
        if (m_buttonActions[i].buttonId == buttonId && m_buttonActions[i].state == state) {
            m_buttonActions[i].label = label;
            m_buttonActions[i].action = std::move(action);
            return;
        }
    }
    if (m_buttonActionCount < MAX_BUTTON_ACTIONS) {
        ButtonAction &slot = m_buttonActions[m_buttonActionCount++];
        slot.buttonId = buttonId;
        slot.state = state;
        slot.label = label;
        slot.action = std::move(action);
    }
}

void Widget::buttonPressed(uint8_t buttonId, ButtonState state) {
    for (uint8_t i = 0; i < m_buttonActionCount; i++) {
        if (m_buttonActions[i].buttonId == buttonId && m_buttonActions[i].state == state) {
            if (m_buttonActions[i].action) {
                m_buttonActions[i].action();
            }
            return;
        }
    }
}

const char *Widget::getButtonLabel(uint8_t buttonId, ButtonState state) const {
    for (uint8_t i = 0; i < m_buttonActionCount; i++) {
        if (m_buttonActions[i].buttonId == buttonId && m_buttonActions[i].state == state) {
            return m_buttonActions[i].label;
        }
    }
    return nullptr;
}

WidgetTimer &Widget::addDrawRefreshFrequency(TimeFrequency frequency) {
    if (m_drawTimer) {
        delete m_drawTimer;
    }
    m_drawTimer = new WidgetTimer(static_cast<uint32_t>(frequency));
    return *m_drawTimer;
}

WidgetTimer &Widget::addUpdateRefreshFrequency(TimeFrequency frequency) {
    if (m_updateTimer) {
        delete m_updateTimer;
    }
    m_updateTimer = new WidgetTimer(static_cast<uint32_t>(frequency));
    return *m_updateTimer;
}

void Widget::resetTimer(WidgetTimer &timer) {
    timer.reset();
}

void Widget::setBusy(bool busy) {
    if (busy) {
        digitalWrite(BUSY_PIN, HIGH);
    } else {
        digitalWrite(BUSY_PIN, LOW);
    }
}

bool Widget::isEnabled() {
    return m_enabled;
}

void Widget::requestDraw() {
    m_drawRequested = true;
}

void Widget::clearDrawRequest() {
    m_drawRequested = false;
}

bool Widget::isItTimeToDraw() {
    if (m_drawRequested) {
        m_drawRequested = false;
        return true;
    }
    if (m_drawTimer) {
        return m_drawTimer->isDue();
    }
    return true;
}

bool Widget::isItTimeToUpdate() {
    if (m_updateTimer) {
        return m_updateTimer->isDue();
    }
    return true;
}

unsigned long Widget::getLastDrawTime() const {
    if (m_drawTimer) {
        return m_drawTimer->getPreviousMillis(); // Return the last time isDue() returned true
    }
    return 0; // If no timer, return 0 (no previous draw time)
}

unsigned long Widget::getLastUpdateTime() const {
    if (m_updateTimer) {
        return m_updateTimer->getPreviousMillis(); // Return the last time isDue() returned true
    }
    return 0; // If no timer, return 0 (no previous update time)
}
