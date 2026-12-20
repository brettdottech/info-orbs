#ifndef WIDGET_SET_H
#define WIDGET_SET_H

#include "ScreenManager.h"
#include "Utils.h"
#include "Widget.h"

#ifndef MAX_WIDGETS
    #define MAX_WIDGETS 5
#endif

class WidgetSet {
public:
    WidgetSet(ScreenManager *sm);
    void add(Widget *widget);
    void drawCurrent(bool force = false);
    void updateCurrent();
    Widget *getCurrent();
    uint8_t getCount() const { return m_widgetCount; }
    uint8_t getCurrentIndex() const { return m_currentWidget; }
    String getNameAt(uint8_t index) const;
    bool setInitialIndex(uint8_t index);
    bool select(uint8_t index);
    void next();
    void prev();
    void buttonPressed(uint8_t buttonId, ButtonState state);
    void showLoading();
    void updateAll();
    bool initialUpdateDone();
    void initializeAllWidgetsData();
    void setClearScreensOnDrawCurrent();

private:
    void showCenteredLine(int screen, const String &text);
    ScreenManager *m_screenManager;
    bool m_clearScreensOnDrawCurrent = true;
    Widget *m_widgets[MAX_WIDGETS] = {nullptr};
    uint8_t m_widgetCount = 0;
    uint8_t m_currentWidget = 0;

    bool m_initialized = false;
    bool m_pendingSwitch = false;

    void switchWidget();
};
#endif // WIDGET_SET_H
