#include "WidgetSet.h"
#include "MainHelper.h"
#include <ArduinoLog.h>

WidgetSet::WidgetSet(ScreenManager *sm) : m_screenManager(sm) {
}

void WidgetSet::add(Widget *widget) {
    if (!widget->isEnabled()) {
        Log.infoln("Widget %s is disabled", widget->getName().c_str());
        return;
    }
    if (m_widgetCount == MAX_WIDGETS) {
        Log.warningln("MAX WIDGETS UNABLE TO ADD");
        return;
    }
    m_widgets[m_widgetCount] = widget;
    m_widgets[m_widgetCount]->setup();
    m_widgetCount++;
}

void WidgetSet::drawCurrent(bool force) {
    Widget *currentWidget = getCurrent();
    if (!currentWidget) {
        return;
    }
    if (m_pendingSwitch) {
        m_pendingSwitch = false;
        m_clearScreensOnDrawCurrent = false;
        switchWidget();
        return;
    }
    if (force || currentWidget->isItTimeToDraw()) {
        Log.traceln("Drawing widget: %s", currentWidget->getName().c_str());
        if (m_clearScreensOnDrawCurrent) {
            m_screenManager->clearAllScreens();
            m_clearScreensOnDrawCurrent = false;
            currentWidget->clearDrawRequest();
            currentWidget->draw(true);
        } else {
            if (force) {
                currentWidget->clearDrawRequest();
            }
            currentWidget->draw(force);
        }
    }
}

void WidgetSet::updateCurrent() {
    Widget *currentWidget = getCurrent();
    if (!currentWidget) {
        return;
    }
    if (currentWidget->isItTimeToUpdate()) {
        Log.traceln("Updating widget: %s", currentWidget->getName().c_str());
        currentWidget->update();
    }
}

Widget *WidgetSet::getCurrent() {
    if (m_widgetCount == 0 || m_currentWidget >= m_widgetCount) {
        return nullptr;
    }
    return m_widgets[m_currentWidget];
}

String WidgetSet::getNameAt(uint8_t index) const {
    if (index >= m_widgetCount || !m_widgets[index]) {
        return "";
    }
    return m_widgets[index]->getName();
}

bool WidgetSet::setInitialIndex(uint8_t index) {
    if (index >= m_widgetCount || !m_widgets[index] || !m_widgets[index]->isEnabled()) {
        return false;
    }
    m_currentWidget = index;
    return true;
}

bool WidgetSet::select(uint8_t index) {
    if (index >= m_widgetCount || !m_widgets[index] || !m_widgets[index]->isEnabled()) {
        return false;
    }
    m_currentWidget = index;
    m_pendingSwitch = true;
    return true;
}

void WidgetSet::buttonPressed(uint8_t buttonId, ButtonState state) {
    Widget *currentWidget = getCurrent();
    if (currentWidget) {
        currentWidget->buttonPressed(buttonId, state);
    }
}

void WidgetSet::setClearScreensOnDrawCurrent() {
    m_clearScreensOnDrawCurrent = true;
}

void WidgetSet::next() {
    if (m_widgetCount == 0) {
        return;
    }
    for (uint8_t tried = 0; tried < m_widgetCount; tried++) {
        m_currentWidget = (m_currentWidget + 1) % m_widgetCount;
        if (m_widgets[m_currentWidget] && m_widgets[m_currentWidget]->isEnabled()) {
            m_pendingSwitch = true;
            return;
        }
    }
}

void WidgetSet::prev() {
    if (m_widgetCount == 0) {
        return;
    }
    for (uint8_t tried = 0; tried < m_widgetCount; tried++) {
        m_currentWidget = (m_currentWidget == 0) ? (m_widgetCount - 1) : (m_currentWidget - 1);
        if (m_widgets[m_currentWidget] && m_widgets[m_currentWidget]->isEnabled()) {
            m_pendingSwitch = true;
            return;
        }
    }
}

void WidgetSet::switchWidget() {
    Widget *currentWidget = getCurrent();
    if (!currentWidget) {
        return;
    }
    m_screenManager->clearAllScreens();
    currentWidget->setup();
    currentWidget->clearDrawRequest();
    uint32_t start = millis();
    currentWidget->draw(true);
    uint32_t end = millis();
    Log.noticeln("Drawing of %s took %u ms", currentWidget->getName().c_str(), static_cast<unsigned long>(end - start));
}

void WidgetSet::showCenteredLine(int screen, const String &text) {
    m_screenManager->selectScreen(screen);
    m_screenManager->fillScreen(TFT_BLACK);
    m_screenManager->setFontColor(TFT_WHITE);
    m_screenManager->drawCentreString(text, ScreenCenterX, ScreenCenterY, 22);
}

void WidgetSet::showLoading() {
    if (MainHelper::hasCustomSplash()) {
        return;
    }
    showCenteredLine(3, I18n::get(t_loadingData));
}

void WidgetSet::updateAll() {
    bool keepSplash = MainHelper::hasCustomSplash();
    for (uint8_t i = 0; i < m_widgetCount; i++) {
        if (m_widgets[i]->isEnabled()) {
            Log.infoln("updating widget %s", m_widgets[i]->getName().c_str());
            if (!keepSplash) {
                showCenteredLine(4, m_widgets[i]->getName());
            }
            m_widgets[i]->update();
        }
    }
}

bool WidgetSet::initialUpdateDone() {
    return m_initialized;
}

void WidgetSet::initializeAllWidgetsData() {
    showLoading();
    updateAll();
    m_initialized = true;
}
