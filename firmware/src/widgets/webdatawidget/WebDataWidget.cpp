
#include "WebDataWidget.h"
#include "TaskFactory.h"
#include <ArduinoLog.h>

WebDataWidget::WebDataWidget(ScreenManager &manager, ConfigManager &config, String url) : Widget(manager, config) {
    m_enabled = (INCLUDE_WEBDATA == WIDGET_ON);
    httpRequestAddress = url;
    m_lastUpdate = 0;
}

WebDataWidget::~WebDataWidget() {
}

void WebDataWidget::setup() {
}

void WebDataWidget::buttonPressed(uint8_t buttonId, ButtonState state) {
}

void WebDataWidget::draw(bool force) {
    for (int i = 0; i < NUM_SCREENS; i++) {
        WebDataModel *data = &m_obj[i];
        if (force) {
            data->setInitializedStatus(false);
        }
        if (data->isChanged() || force) {
            m_manager.selectScreen(i);
            data->draw(m_manager);

            data->setChangedStatus(false);
        }
    }
}

void WebDataWidget::update(bool force) {
    if (httpRequestAddress.isEmpty()) {
        return;
    }
    if (m_requestInFlight) {
        if (force) {
            TaskManager::getInstance()->promoteTask(httpRequestAddress);
        }
        return;
    }

    if (force || m_lastUpdate == 0 || (millis() - m_lastUpdate) >= m_updateDelay) {
        auto task = TaskFactory::createHttpGetTask(httpRequestAddress, [this](int httpCode, const String &response) {
            processResponse(httpCode, response);
        });

        if (TaskManager::getInstance()->addTask(std::move(task), force)) {
            m_requestInFlight = true;
            m_lastUpdate = millis();
        } else {
            m_lastUpdate = millis();
            Log.warningln("WebDataWidget failed to queue request for %s", httpRequestAddress.c_str());
        }
    }
}

void WebDataWidget::processResponse(int httpCode, const String &response) {
    m_requestInFlight = false;
    m_lastUpdate = millis();

    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, response);
        if (!error) {
            if (doc["interval"].is<int>()) {
                int interval = doc["interval"].as<int>();
                m_updateDelay = static_cast<unsigned long>(interval >= 1000 ? interval : 1000);
            }
            JsonArray array;
            if (doc["displays"].is<JsonArray>()) {
                array = doc["displays"].as<JsonArray>();
            } else if (doc.is<JsonArray>()) {
                // Handle legacy response that doesn't have response level data
                array = doc.as<JsonArray>();
            }
            size_t count = (array.size() < NUM_SCREENS) ? array.size() : NUM_SCREENS;
            for (size_t i = 0; i < count; i++) {
                m_obj[i].parseData(array[i].as<JsonObject>(), m_defaultColor, m_defaultBackground);
            }
        } else {
            Log.errorln("WebDataWidget deserializeJson() failed: %s", error.c_str());
        }
    } else {
        Log.errorln("WebDataWidget HTTP request failed, error: %d", httpCode);
    }
}

String WebDataWidget::getName() {
    return "WebData";
}