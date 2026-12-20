#include "GlobalTime.h"

#include "ConfigManager.h"
#include "TimezoneDb.h"
#include "Translations.h"
#include "config_helper.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>

GlobalTime *GlobalTime::m_instance = nullptr;

GlobalTime::GlobalTime() {
    ConfigManager *cm = ConfigManager::getInstance();
    m_timezoneLocation = cm->getConfigString("timezoneLoc", m_timezoneLocation); // config added in MainHelper
    String trimmedTz(m_timezoneLocation.c_str());
    trimmedTz.trim();
    m_timezoneLocation = trimmedTz.c_str();
    m_posixTz = TimezoneDb::lookupPosixTz(m_timezoneLocation.c_str());
    int clockFormat = cm->getConfigInt("clockFormat", CLOCK_FORMAT); // config added in ClockWidget
    m_ntpServer = cm->getConfigString("ntpServer", m_ntpServer); // config added in MainHelper
    Log.infoln("GlobalTime initialized, tzLoc=%s (%s), clockFormat=%d, ntpServer=%s",
               m_timezoneLocation.c_str(),
               m_posixTz ? "offline" : "API fallback",
               clockFormat,
               m_ntpServer.c_str());
    m_format24hour = (clockFormat == CLOCK_FORMAT_24_HOUR);
    m_timeClient = new NTPClient(m_udp, m_ntpServer.c_str(), 0, m_updateInterval);
    m_timeClient->begin();
}

GlobalTime::~GlobalTime() {
    delete m_timeClient;
}

GlobalTime *GlobalTime::getInstance() {
    if (m_instance == nullptr) {
        m_instance = new GlobalTime();
    }
    return m_instance;
}

time_t GlobalTime::getUnixEpochIfAvailable() {
    return m_instance ? m_instance->getUnixEpoch() : 0;
}

void GlobalTime::updateTime(bool force) {
    // Rollover-safe, drift-free 1s scheduler (advances by whole 1000ms periods)
    uint32_t now = millis();
    uint32_t elapsed = now - static_cast<uint32_t>(m_updateTimer);
    if (!force && elapsed < m_oneSecond) {
        return;
    }
    if (elapsed >= m_oneSecond) {
        m_updateTimer += m_oneSecond * (elapsed / m_oneSecond);
    }

    // Gate NTPClient::update() so an unreachable NTP server cannot stall loop()
    // by ~1s on every tick (failed forceUpdate() does not advance _lastUpdate).
    uint32_t ntpRetryInterval = m_timeClient->isTimeSet() ? m_ntpRetryInterval : m_ntpInitialRetryInterval;
    if (force || m_lastNtpAttempt == 0 || static_cast<uint32_t>(now - m_lastNtpAttempt) >= ntpRetryInterval) {
        m_lastNtpAttempt = now;
        if (m_timeClient->update()) {
            m_lastNtpSync = now;
        } else if (m_timeClient->isTimeSet() && static_cast<uint32_t>(now - m_lastNtpSync) >= m_updateInterval + m_ntpRetryInterval) {
            Log.warningln("NTP update failed (server not responding), will retry later");
        }
    }

    if (m_timeClient->isTimeSet()) {
        // NTP time is valid
        time_t currentEpoch = m_timeClient->getEpochTime();
        unsigned long utcEpoch = (m_timeZoneOffset != -1)
                                     ? static_cast<unsigned long>(currentEpoch - m_timeZoneOffset)
                                     : static_cast<unsigned long>(currentEpoch);
        if (m_posixTz != nullptr) {
            unsigned long currentMinute = utcEpoch / 60UL;
            if (m_timeZoneOffset == -1 || force || currentMinute != m_lastPosixCheckMinute) {
                int newOffset = 0;
                if (TimezoneDb::computeOffsetSeconds(m_posixTz, static_cast<time_t>(utcEpoch), newOffset)) {
                    m_lastPosixCheckMinute = currentMinute;
                    if (newOffset != m_timeZoneOffset) {
                        m_timeZoneOffset = newOffset;
                        m_timeClient->setTimeOffset(m_timeZoneOffset);
                        Log.infoln("Timezone Offset from offline DB (%s): %d", m_timezoneLocation.c_str(), m_timeZoneOffset);
                    }
                }
            }
        } else {
            bool needsInitialTz = (m_timeZoneOffset == -1);
            bool needsDstRefresh = (!needsInitialTz && m_nextTimeZoneUpdate > 0 && utcEpoch > m_nextTimeZoneUpdate);
            uint32_t tzRetryInterval = needsInitialTz ? m_tzInitialRetryInterval : m_tzRetryInterval;
            if ((needsInitialTz || needsDstRefresh) &&
                (m_lastTzApiAttempt == 0 || static_cast<uint32_t>(now - m_lastTzApiAttempt) >= tzRetryInterval)) {
                getTimeZoneOffsetFromAPI();
            }
        }
        m_unixEpoch = m_timeClient->getEpochTime();
        m_minute = minute(m_unixEpoch);
        if (m_format24hour) {
            m_hour = hour(m_unixEpoch);
        } else {
            m_hour = hourFormat12(m_unixEpoch);
        }
        m_hour24 = hour(m_unixEpoch);
        m_second = second(m_unixEpoch);

        m_day = day(m_unixEpoch);
        m_month = month(m_unixEpoch);
        m_monthName = i18n(t_months, m_month - 1);
        m_year = year(m_unixEpoch);
        m_weekday = i18n(t_weekdays, weekday(m_unixEpoch) - 1);
        m_time = String(m_hour) + ":" + (m_minute < 10 ? "0" + String(m_minute) : String(m_minute));
    }
}

void GlobalTime::getHourAndMinute(int &hour, int &minute) {
    hour = m_hour;
    minute = m_minute;
}

int GlobalTime::getHour() {
    return m_hour;
}

int GlobalTime::getHour24() {
    return m_hour24;
}

String GlobalTime::getHourPadded() {
    if (m_hour < 10) {
        return "0" + String(m_hour);
    } else {
        return String(m_hour);
    }
}

int GlobalTime::getMinute() {
    return m_minute;
}

String GlobalTime::getMinutePadded() {
    if (m_minute < 10) {
        return "0" + String(m_minute);
    } else {
        return String(m_minute);
    }
}

int GlobalTime::getSecond() {
    return m_second;
}

time_t GlobalTime::getUnixEpoch() {
    return m_unixEpoch;
}

int GlobalTime::getDay() {
    return m_day;
}

int GlobalTime::getMonth() {
    return m_month;
}

String GlobalTime::getMonthName() {
    return m_monthName;
}

int GlobalTime::getYear() {
    return m_year;
}

String GlobalTime::getTime() {
    return m_time;
}

String GlobalTime::getWeekday() {
    return m_weekday;
}

String GlobalTime::getDayAndMonth() {
#ifdef WEATHER_UNITS_METRIC
    String retVal = i18n(t_dayMonthFormat);
    retVal.replace("%d", String(m_day));
    retVal.replace("%B", m_monthName);
    return retVal;
#else
    return m_monthName + " " + String(m_day);
#endif
}

bool GlobalTime::isPM() {
    return hour(m_unixEpoch) >= 12;
}

void GlobalTime::getTimeZoneOffsetFromAPI() {
    m_lastTzApiAttempt = millis();

    String encodedLocation(m_timezoneLocation.c_str());
    encodedLocation.trim();
    encodedLocation.replace(" ", "%20");
    String url = String(TIMEZONE_API_URL) + "?timeZone=" + encodedLocation;

    HTTPClient http;
    if (!http.begin(url)) {
        Log.warningln("Failed to initialize HTTP client for timezone API");
        return;
    }
    http.setConnectTimeout(5000);
    http.setTimeout(10000);

    int httpCode = http.GET();

    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, http.getString());
        if (!error && !doc["currentUtcOffset"]["seconds"].isNull()) {
            m_timeZoneOffset = doc["currentUtcOffset"]["seconds"].as<int>();
            m_nextTimeZoneUpdate = 0;
            if (doc["hasDayLightSaving"].as<bool>()) {
                bool dstActive = doc["isDayLightSavingActive"].as<bool>();
                String dstTransition = dstActive
                                           ? doc["dstInterval"]["dstEnd"].as<String>()
                                           : doc["dstInterval"]["dstStart"].as<String>();

                if (dstTransition.length() >= 19 && dstTransition != "null") {
                    int yearVal = dstTransition.substring(0, 4).toInt();
                    if (yearVal >= 1970) {
                        tmElements_t m_temp_t;
                        m_temp_t.Year = yearVal - 1970;
                        m_temp_t.Month = dstTransition.substring(5, 7).toInt();
                        m_temp_t.Day = dstTransition.substring(8, 10).toInt();
                        m_temp_t.Hour = dstTransition.substring(11, 13).toInt();
                        m_temp_t.Minute = dstTransition.substring(14, 16).toInt();
                        m_temp_t.Second = dstTransition.substring(17, 19).toInt();
                        m_nextTimeZoneUpdate = makeTime(m_temp_t) + random(5 * 60); // Randomize update by 5 minutes to avoid flooding the API
                    }
                }
            }
            Log.infoln("Timezone Offset from API: %d; Next timezone update: %u", m_timeZoneOffset, static_cast<unsigned int>(m_nextTimeZoneUpdate));
            m_timeClient->setTimeOffset(m_timeZoneOffset);
        } else {
            Log.warningln("Deserialization error on timezone offset API response");
        }
    } else {
        Log.warningln("Failed to get timezone offset from API (HTTP %d)", httpCode);
    }
    http.end();
}

bool GlobalTime::getFormat24Hour() {
    return m_format24hour;
}

bool GlobalTime::setFormat24Hour(bool format24hour) {
    m_format24hour = format24hour;
    return m_format24hour;
}

int GlobalTime::getTimeZoneOffset() {
    return m_timeZoneOffset;
}
