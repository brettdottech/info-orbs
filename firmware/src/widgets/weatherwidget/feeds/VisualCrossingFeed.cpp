#include "VisualCrossingFeed.h"
#include "../WeatherTranslations.h"
#include "GlobalTime.h"
#include "TaskFactory.h"
#include "config_helper.h"
#include <HTTPClient.h>

VisualCrossingFeed::VisualCrossingFeed(const String &apiKey, int units)
    : apiKey(apiKey), m_units(units) {}

void VisualCrossingFeed::setupConfig(ConfigManager &config) {

    config.addConfigString("WeatherWidget", "weatherLocation", &m_weatherLocation, 40, t_weatherLocation);
}

bool VisualCrossingFeed::getWeatherData(WeatherDataModel &model, bool highPriority) {

    String tempUnits = m_units == 0 ? "metric" : "us";

    String lang = I18n::getLanguageString();
    if (lang != "en" && lang != "de" && lang != "fr") {
        // Language is not supported on visualcrossing -> use english
        lang = "en";
    }

    String encodedLocation(m_weatherLocation.c_str());
    encodedLocation.trim();
    encodedLocation.replace(" ", "%20");
    String httpRequestAddress = String(WEATHER_VISUALCROSSING_API_URL) +
                                encodedLocation + "/next3days?key=" + apiKey + "&unitGroup=" + tempUnits +
                                "&include=days,current&iconSet=icons1&lang=" + lang;

    auto task = TaskFactory::createHttpGetTask(
        httpRequestAddress, [this, &model](int httpCode, const String &response) { processResponse(httpCode, response, model); }, [this](int httpCode, String &response) { preProcessResponse(httpCode, response); });

    if (!task) {
        Log.errorln("Failed to create weather task");
        return false;
    }

    bool success = TaskManager::getInstance()->addTask(std::move(task), highPriority);
    if (!success) {
        Log.errorln("Failed to add weather task");
    }

    return success;
}

void VisualCrossingFeed::preProcessResponse(int httpCode, String &response) {
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument filter;
        filter["resolvedAddress"] = true;
        filter["currentConditions"]["temp"] = true;
        filter["currentConditions"]["windspeed"] = true;
        filter["currentConditions"]["winddir"] = true;
        filter["currentConditions"]["sunriseEpoch"] = true;
        filter["currentConditions"]["sunsetEpoch"] = true;
        filter["days"][0]["description"] = true;
        filter["currentConditions"]["icon"] = true;
        filter["days"][0]["icon"] = true;
        filter["days"][0]["tempmax"] = true;
        filter["days"][0]["tempmin"] = true;
        filter["days"][0]["precipprob"] = true;
        filter["days"][0]["windspeed"] = true;
        filter["days"][0]["winddir"] = true;

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, response, DeserializationOption::Filter(filter));

        if (!error) {
            response = doc.as<String>();
        } else {
            // Handle JSON deserialization error
            Log.errorln("Deserialization failed: %s", error.c_str());
        }
    }
}

void VisualCrossingFeed::processResponse(int httpCode, const String &response, WeatherDataModel &model) {
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, response);

        if (!error) {
            if (doc["resolvedAddress"].is<const char *>()) {
                model.setCityName(doc["resolvedAddress"].as<String>());
            }
            model.setCurrentTemperature(doc["currentConditions"]["temp"].as<float>());
            if (doc["days"][0]["description"].is<const char *>()) {
                model.setCurrentText(doc["days"][0]["description"].as<String>());
            }

            if (doc["currentConditions"]["icon"].is<const char *>()) {
                model.setCurrentIcon(doc["currentConditions"]["icon"].as<String>());
            }
            model.setTodayHigh(doc["days"][0]["tempmax"].as<float>());
            model.setTodayLow(doc["days"][0]["tempmin"].as<float>());
            if (!doc["currentConditions"]["sunriseEpoch"].isNull() && !doc["currentConditions"]["sunsetEpoch"].isNull()) {
                model.setSunrise(static_cast<time_t>(doc["currentConditions"]["sunriseEpoch"].as<long>()));
                model.setSunset(static_cast<time_t>(doc["currentConditions"]["sunsetEpoch"].as<long>()));
            }
            if (!doc["currentConditions"]["windspeed"].isNull() && !doc["currentConditions"]["winddir"].isNull()) {
                model.setWindSpeed(doc["currentConditions"]["windspeed"].as<float>());
                model.setWindDeg(doc["currentConditions"]["winddir"].as<float>());
            }
            for (int i = 0; i < 3; i++) {
                if (doc["days"][i + 1]["icon"].is<const char *>()) {
                    model.setDayIcon(i, doc["days"][i + 1]["icon"].as<String>());
                }
                model.setDayHigh(i, doc["days"][i + 1]["tempmax"].as<float>());
                model.setDayLow(i, doc["days"][i + 1]["tempmin"].as<float>());
                if (!doc["days"][i + 1]["precipprob"].isNull()) {
                    model.setDayPrecip(i, doc["days"][i + 1]["precipprob"].as<float>());
                }
                if (!doc["days"][i + 1]["windspeed"].isNull()) {
                    float wSpd = doc["days"][i + 1]["windspeed"].as<float>();
                    float wDeg = !doc["days"][i + 1]["winddir"].isNull() ? doc["days"][i + 1]["winddir"].as<float>() : NaN;
                    model.setDayWind(i, wSpd, wDeg);
                }
            }
        } else {
            // Handle JSON deserialization error
            Log.errorln("Deserialization failed: %s", error.c_str());
        }
    } else {
        Log.errorln("HTTP request failed, error code: %d", httpCode);
    }
}
