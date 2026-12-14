#ifndef WEB_DATA_WIDGET_H
#define WEB_DATA_WIDGET_H

#include "Widget.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>

#include "Utils.h"
#include "WebDataModel.h"

class WebDataWidget : public Widget {
public:
    WebDataWidget(ScreenManager &manager, ConfigManager &config, String url);
    ~WebDataWidget() override;
    void setup() override;
    void update(bool force = false) override;
    void draw(bool force = false) override;
    void buttonPressed(uint8_t buttonId, ButtonState state) override;
    String getName() override;

private:
    void processResponse(int httpCode, const String &response);

    unsigned long m_lastUpdate = 0;
    unsigned long m_updateDelay = 5000;
    bool m_requestInFlight = false;
    String httpRequestAddress;
    WebDataModel m_obj[NUM_SCREENS];
    int32_t m_defaultColor = TFT_WHITE;
    int32_t m_defaultBackground = TFT_BLACK;
};
#endif // WEB_DATA_WIDGET_H
