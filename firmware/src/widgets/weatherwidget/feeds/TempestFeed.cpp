#include "TempestFeed.h"
#include "../WeatherTranslations.h"
#include "GlobalTime.h"
#include "TaskFactory.h"
#include "config_helper.h"
#include <HTTPClient.h>

TempestFeed::TempestFeed(const String &apiKey, int units)
    : apiKey(apiKey), m_units(units) {}

void TempestFeed::setupConfig(ConfigManager &config) {
    // Define the configuration for stationId and stationName
    config.addConfigString("WeatherWidget", "tempestStatId", &m_stationId, 10, t_tempestStationId);
    config.addConfigString("WeatherWidget", "tempestStatName", &m_stationName, 15, t_tempestStationName);
}

bool TempestFeed::getWeatherData(WeatherDataModel &model, bool highPriority) {

    Log.traceln("TempestFeed: Fetching weather data for stationId=%s, stationName=%s", m_stationId.c_str(), m_stationName.c_str());

    String lang = I18n::getLanguageString();

    String tempUnits = m_units == 0 ? "c" : "f";
    String windUnits = m_units == 0 ? "kph" : "mph";

    String httpRequestAddress = String(m_proxyUrl.c_str()) + "?station_id=" + String(m_stationId.c_str()) +
                                "&units_temp=" + tempUnits + "&units_wind=" + windUnits + "&units_pressure=mb&units_precip=in&units_distance=mi&api_key=" + apiKey;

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

void TempestFeed::preProcessResponse(int httpCode, String &response) {
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument filter;
        filter["current_conditions"]["air_temperature"] = true;
        filter["current_conditions"]["icon"] = true;
        filter["current_conditions"]["wind_avg"] = true;
        filter["current_conditions"]["wind_direction"] = true;
        filter["forecast"]["daily"][0]["air_temp_high"] = true;
        filter["forecast"]["daily"][0]["air_temp_low"] = true;
        filter["forecast"]["daily"][0]["precip_probability"] = true;
        filter["forecast"]["daily"][0]["wind_avg"] = true;
        filter["forecast"]["daily"][0]["wind_direction"] = true;
        filter["forecast"]["daily"][0]["conditions"] = true;
        filter["forecast"]["daily"][0]["icon"] = true;
        filter["forecast"]["daily"][0]["sunrise"] = true;
        filter["forecast"]["daily"][0]["sunset"] = true;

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

void TempestFeed::processResponse(int httpCode, const String &response, WeatherDataModel &model) {
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, response);

        if (!error) {
            model.setCityName(String(m_stationName.c_str())); // Convert std::string to String
            model.setCurrentTemperature(doc["current_conditions"]["air_temperature"].as<float>());
            if (doc["forecast"]["daily"][0]["conditions"].is<const char *>()) {
                model.setCurrentText(doc["forecast"]["daily"][0]["conditions"].as<String>());
            }

            const char *curIcon = doc["current_conditions"]["icon"] | "";
            model.setCurrentIcon(translateIcon(curIcon));
            model.setTodayHigh(doc["forecast"]["daily"][0]["air_temp_high"].as<float>());
            model.setTodayLow(doc["forecast"]["daily"][0]["air_temp_low"].as<float>());
            if (!doc["forecast"]["daily"][0]["sunrise"].isNull() && !doc["forecast"]["daily"][0]["sunset"].isNull()) {
                model.setSunrise(static_cast<time_t>(doc["forecast"]["daily"][0]["sunrise"].as<long>()));
                model.setSunset(static_cast<time_t>(doc["forecast"]["daily"][0]["sunset"].as<long>()));
            }
            if (!doc["current_conditions"]["wind_avg"].isNull() && !doc["current_conditions"]["wind_direction"].isNull()) {
                model.setWindSpeed(doc["current_conditions"]["wind_avg"].as<float>());
                model.setWindDeg(doc["current_conditions"]["wind_direction"].as<float>());
            }
            for (int i = 0; i < 3; i++) {
                const char *dayIcon = doc["forecast"]["daily"][i + 1]["icon"] | "";
                model.setDayIcon(i, translateIcon(dayIcon));
                model.setDayHigh(i, doc["forecast"]["daily"][i + 1]["air_temp_high"].as<float>());
                model.setDayLow(i, doc["forecast"]["daily"][i + 1]["air_temp_low"].as<float>());
                if (!doc["forecast"]["daily"][i + 1]["precip_probability"].isNull()) {
                    model.setDayPrecip(i, doc["forecast"]["daily"][i + 1]["precip_probability"].as<float>());
                }
                if (!doc["forecast"]["daily"][i + 1]["wind_avg"].isNull()) {
                    float wSpd = doc["forecast"]["daily"][i + 1]["wind_avg"].as<float>();
                    float wDeg = !doc["forecast"]["daily"][i + 1]["wind_direction"].isNull() ? doc["forecast"]["daily"][i + 1]["wind_direction"].as<float>() : NaN;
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

String TempestFeed::translateIcon(const std::string &icon) {
    // Define the mapping of input strings to simplified weather icons
    static const std::unordered_map<std::string, std::string> iconMapping = {
        {"clear-day", "clear-day"},
        {"clear-night", "clear-night"},
        {"partly-cloudy-day", "partly-cloudy-day"},
        {"partly-cloudy-night", "partly-cloudy-night"},
        {"cloudy", "partly-cloudy-day"}, // Map cloudy to partly-cloudy-day
        {"rain", "rain"},
        {"rainy", "rain"},
        {"sleet", "rain"},
        {"possibly-rain-day", "rain"},
        {"possibly-rain-night", "rain"},
        {"possibly-sleet-day", "rain"},
        {"possibly-sleet-night", "rain"},
        {"snow", "snow"},
        {"possibly-snow-day", "snow"},
        {"possibly-snow-night", "snow"},
        {"fog", "fog"},
        {"foggy", "fog"},
        {"hail", "rain"}, // Example: treat hail as rain
        {"thunderstorm", "rain"}, // Example: treat thunderstorm as rain
        {"possibly-thunderstorm-day", "rain"}, // Example: treat thunderstorm as rain
        {"possibly-thunderstorm-night", "rain"}, // Example: treat thunderstorm as rain
        {"wind", "clear-day"}, // Example: map windy to clear-day
        {"windy", "clear-day"}, // Example: map windy to clear-day
        {"tornado", "rain"} // Example: treat tornado as rain
    };

    // Find the icon in the mapping and return the corresponding simplified value
    auto it = iconMapping.find(icon);
    if (it != iconMapping.end()) {
        return String(it->second.c_str());
    }
    return "clear-day";
}
