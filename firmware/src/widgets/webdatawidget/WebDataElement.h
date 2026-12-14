#ifndef WEB_DATA_ELEMENT_H
#define WEB_DATA_ELEMENT_H

#include "ScreenManager.h"
#include <ArduinoJson.h>

class WebDataElement {
public:
    virtual ~WebDataElement() = default;

    bool isChanged();
    void setChangedStatus(bool changed);

    virtual void parseData(const JsonObject &doc, int32_t defaultColor, int32_t defaultBackground) = 0;

    virtual void draw(ScreenManager &manager) = 0;

protected:
    bool m_changed = false;
};
#endif
