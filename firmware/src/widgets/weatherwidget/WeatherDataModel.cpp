#include "WeatherDataModel.h"
#include "MainHelper.h"
#include "Utils.h"

WeatherDataModel::WeatherDataModel() {
}

WeatherDataModel &WeatherDataModel::setCityName(String city) {
    if (m_cityName != city) {
        m_cityName = city;
        m_changed = true;
    }
    return *this;
}

String WeatherDataModel::getCityName() {
    return m_cityName;
}

WeatherDataModel &WeatherDataModel::setCurrentText(String text) {
    if (m_currentWeatherText != text) {
        m_currentWeatherText = text;
        m_changed = true;
    }
    return *this;
}

String WeatherDataModel::getCurrentText() {
    return m_currentWeatherText;
}

WeatherDataModel &WeatherDataModel::setCurrentIcon(String icon) {
    if (m_currentWeatherIcon != icon) {
        m_currentWeatherIcon = icon;
        m_changed = true;
    }
    return *this;
}

String WeatherDataModel::getCurrentIcon() {
    return m_currentWeatherIcon;
}

WeatherDataModel &WeatherDataModel::setCurrentTemperature(float degrees) {
    if (m_currentWeatherDeg != degrees) {
        m_currentWeatherDeg = degrees;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getCurrentTemperature() {
    return m_currentWeatherDeg;
}

String WeatherDataModel::getCurrentTemperature(int8_t digits) {
    return Utils::formatFloat(m_currentWeatherDeg, digits) + "°";
}

WeatherDataModel &WeatherDataModel::setTodayHigh(float high) {
    if (m_todayHigh != high) {
        m_todayHigh = high;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getTodayHigh() {
    return m_todayHigh;
}

String WeatherDataModel::getTodayHigh(int8_t digits) {
    return Utils::formatFloat(m_todayHigh, digits) + "°";
}

WeatherDataModel &WeatherDataModel::setTodayLow(float low) {
    if (m_todayLow != low) {
        m_todayLow = low;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getTodayLow() {
    return m_todayLow;
}

String WeatherDataModel::getTodayLow(int8_t digits) {
    return Utils::formatFloat(m_todayLow, digits) + "°";
}

WeatherDataModel &WeatherDataModel::setDaysIcons(String *icons) {
    if (!icons) {
        return *this;
    }
    for (int i = 0; i < 3; i++) {
        setDayIcon(i, icons[i]);
    }
    return *this;
}

String &WeatherDataModel::getDaysIcons() {
    return *m_daysIcons;
}

WeatherDataModel &WeatherDataModel::setDayIcon(int num, String icon) {
    if (num >= 0 && num < 3 && m_daysIcons[num] != icon) {
        m_daysIcons[num] = icon;
        m_changed = true;
    }
    return *this;
}

String WeatherDataModel::getDayIcon(int num) {
    if (num < 0 || num >= 3) {
        return "";
    }
    return m_daysIcons[num];
}

WeatherDataModel &WeatherDataModel::setDaysLows(float *lows) {
    if (!lows) {
        return *this;
    }
    for (int i = 0; i < 3; i++) {
        setDayLow(i, lows[i]);
    }
    return *this;
}

WeatherDataModel &WeatherDataModel::setDayLow(int num, float low) {
    if (num >= 0 && num < 3 && m_daysLow[num] != low) {
        m_daysLow[num] = low;
        m_changed = true;
    }
    return *this;
}

float &WeatherDataModel::getDaysLows() {
    return *m_daysLow;
}

float WeatherDataModel::getDayLow(int num) {
    if (num < 0 || num >= 3) {
        return NaN;
    }
    return m_daysLow[num];
}

String WeatherDataModel::getDayLow(int8_t num, int8_t digits) {
    if (num < 0 || num >= 3 || m_daysLow[num] == NaN) {
        return "";
    }
    return Utils::formatFloat(m_daysLow[num], digits) + "°";
}

WeatherDataModel &WeatherDataModel::setDaysHighs(float highs[3]) {
    for (int i = 0; i < 3; i++) {
        setDayHigh(i, highs[i]);
    }
    return *this;
}

float &WeatherDataModel::getDaysHighs() {
    return *m_daysHigh;
}

float WeatherDataModel::getDayHigh(int num) {
    if (num < 0 || num >= 3) {
        return NaN;
    }
    return m_daysHigh[num];
}

String WeatherDataModel::getDayHigh(int8_t num, int8_t digits) {
    if (num < 0 || num >= 3 || m_daysHigh[num] == NaN) {
        return "";
    }
    return Utils::formatFloat(m_daysHigh[num], digits) + "°";
}

WeatherDataModel &WeatherDataModel::setDayHigh(int num, float high) {
    if (num >= 0 && num < 3 && m_daysHigh[num] != high) {
        m_daysHigh[num] = high;
        m_changed = true;
    }
    return *this;
}

WeatherDataModel &WeatherDataModel::setDayPrecip(int num, float pct) {
    if (num < 0 || num >= 3) {
        return *this;
    }
    if (pct != NaN) {
        if (pct < 0.0f)
            pct = 0.0f;
        if (pct > 100.0f)
            pct = 100.0f;
    }
    if (m_daysPrecip[num] != pct) {
        m_daysPrecip[num] = pct;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getDayPrecip(int num) {
    if (num < 0 || num >= 3) {
        return NaN;
    }
    return m_daysPrecip[num];
}

String WeatherDataModel::getDayPrecipStr(int8_t num) {
    if (num < 0 || num >= 3 || m_daysPrecip[num] == NaN) {
        return "--";
    }
    return String(static_cast<int>(roundf(m_daysPrecip[num]))) + "%";
}

WeatherDataModel &WeatherDataModel::setDayWind(int num, float speed, float deg) {
    if (num < 0 || num >= 3) {
        return *this;
    }
    if (m_daysWindSpeed[num] != speed || m_daysWindDeg[num] != deg) {
        m_daysWindSpeed[num] = speed;
        m_daysWindDeg[num] = deg;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getDayWindSpeed(int num) {
    if (num < 0 || num >= 3) {
        return NaN;
    }
    return m_daysWindSpeed[num];
}

float WeatherDataModel::getDayWindDeg(int num) {
    if (num < 0 || num >= 3) {
        return NaN;
    }
    return m_daysWindDeg[num];
}

WeatherDataModel &WeatherDataModel::setWindSpeed(float speed) {
    if (m_windSpeed != speed) {
        m_windSpeed = speed;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getWindSpeed() {
    return m_windSpeed;
}

WeatherDataModel &WeatherDataModel::setWindDeg(float deg) {
    if (m_windDeg != deg) {
        m_windDeg = deg;
        m_changed = true;
    }
    return *this;
}

float WeatherDataModel::getWindDeg() {
    return m_windDeg;
}

bool WeatherDataModel::hasWind() {
    return m_windSpeed != NaN && m_windSpeed >= 0.0f && m_windDeg != NaN;
}

WeatherDataModel &WeatherDataModel::setSunrise(time_t sunrise) {
    if (m_sunrise != sunrise) {
        m_sunrise = sunrise;
        m_changed = true;
    }
    if (hasSunTimes()) {
        MainHelper::setSunTimes(m_sunrise, m_sunset);
    }
    return *this;
}

time_t WeatherDataModel::getSunrise() {
    return m_sunrise;
}

WeatherDataModel &WeatherDataModel::setSunset(time_t sunset) {
    if (m_sunset != sunset) {
        m_sunset = sunset;
        m_changed = true;
    }
    if (hasSunTimes()) {
        MainHelper::setSunTimes(m_sunrise, m_sunset);
    }
    return *this;
}

time_t WeatherDataModel::getSunset() {
    return m_sunset;
}

bool WeatherDataModel::hasSunTimes() {
    return m_sunrise > 0 && m_sunset > m_sunrise;
}

bool WeatherDataModel::isChanged() {
    return m_changed;
}
WeatherDataModel &WeatherDataModel::setChangedStatus(bool changed) {
    m_changed = changed;
    return *this;
}
