#include "Button.h"
#include "config_helper.h"

/**
 * After calling begin() make sure to attach an interrupt handler in main.cpp that will call isrButtonChange()
 */
Button::Button() : m_pin(0),
                   m_pinLevel(RELEASED_LEVEL), m_state(BTN_NOTHING),
                   m_hasChanged(false), m_lastPinLevelChange(0) {}

void Button::begin(uint8_t pin) {
    m_pin = pin;
    pinMode(m_pin, BUTTON_MODE);
}

void IRAM_ATTR Button::isrButtonChange() {
    unsigned long now = millis();
    portENTER_CRITICAL_ISR(&m_mux);
    if (now - m_lastPinLevelChange < DEBOUNCE_TIME) {
        portEXIT_CRITICAL_ISR(&m_mux);
        return;
    }

    bool newPinLevel = digitalRead(m_pin);
    if (newPinLevel != m_pinLevel) {
        m_pinLevel = newPinLevel;
        m_lastPinLevelChange = now;
        if (m_pinLevel == RELEASED_LEVEL) {
            // Button was now released
            // We now check if this was a short, medium or long press
            unsigned long duration = now - m_pressedSince;
            if (duration >= VERY_LONG_PRESS_TIME) { // Added very long check
                m_state = BTN_VERY_LONG;
            } else if (duration >= LONG_PRESS_TIME) {
                m_state = BTN_LONG;
            } else if (duration >= MEDIUM_PRESS_TIME) {
                m_state = BTN_MEDIUM;
            } else {
                m_state = BTN_SHORT;
            }
            m_hasChanged = true;
        } else {
            // Start button press (do not overwrite an unconsumed release event)
            m_pressedSince = now;
        }
    }
    portEXIT_CRITICAL_ISR(&m_mux);
}

bool Button::has_changed() {
    portENTER_CRITICAL(&m_mux);
    bool changed = m_hasChanged;
    if (changed) {
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return changed;
}

bool Button::pressedShort() {
    portENTER_CRITICAL(&m_mux);
    bool matched = (m_hasChanged && m_state == BTN_SHORT);
    if (matched) {
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return matched;
}

bool Button::pressedMedium() {
    portENTER_CRITICAL(&m_mux);
    bool matched = (m_hasChanged && m_state == BTN_MEDIUM);
    if (matched) {
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return matched;
}

bool Button::pressedLong() {
    portENTER_CRITICAL(&m_mux);
    bool matched = (m_hasChanged && m_state == BTN_LONG);
    if (matched) {
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return matched;
}

bool Button::pressedVeryLong() {
    portENTER_CRITICAL(&m_mux);
    bool matched = (m_hasChanged && m_state == BTN_VERY_LONG);
    if (matched) {
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return matched;
}

ButtonState Button::getState() {
    portENTER_CRITICAL(&m_mux);
    ButtonState state = BTN_NOTHING;
    if (m_hasChanged) {
        state = m_state;
        m_hasChanged = false;
    }
    portEXIT_CRITICAL(&m_mux);
    return state;
}
