#include "5ZoneWidget.h"
#include "5ZoneTranslations.h"
#include "TaskFactory.h"
#include "TimezoneDb.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>
#include <math.h>

namespace {
    std::string trimWhitespace(const std::string &str) {
        size_t start = str.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) {
            return "";
        }
        size_t end = str.find_last_not_of(" \t\r\n");
        return str.substr(start, end - start + 1);
    }
} // namespace

FiveZoneWidget::FiveZoneWidget(ScreenManager &manager, ConfigManager &config) : Widget(manager, config) {
    m_enabled = (INCLUDE_5ZONE == WIDGET_ON);
    m_time = GlobalTime::getInstance();

    addDrawRefreshFrequency(TimeFrequency::OneSecond);
    addUpdateRefreshFrequency(TimeFrequency::OneSecond);

    m_config.addConfigBool("FiveZoneWidget", "5zoEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigBool("FiveZoneWidget", "showBizHours", &m_showBizHours, t_5zoneShowBizHours, false);
    m_config.setLiveUpdatable("FiveZoneWidget", "showBizHours");

    for (int i = 0; i < MAX_ZONES; i++) {
        const char *zoneName = strdup((String("5zoZoneName") + String(i)).c_str());
        const char *zoneDesc = strdup((i18nStr(t_5zoneDesc) + " " + String(i) + ": ").c_str());
        m_config.addConfigString("FiveZoneWidget", zoneName, &m_timeZones[i].locName, 50, zoneDesc, false);

        const char *zoneTZ = strdup((String("5zoZoneInfo") + String(i)).c_str());
        const char *zoneTZDesc = strdup((i18nStr(t_5zoneTZDesc) + " " + String(i) + ": ").c_str());
        m_config.addConfigString("FiveZoneWidget", zoneTZ, &m_timeZones[i].tzInfo, 50, zoneTZDesc, false);

        const char *zoneWorkStart = strdup((String("5zoZoneWstart") + String(i)).c_str());
        const char *zoneWorkStartDesc = strdup((i18nStr(t_5zoneWorkStartDesc) + " " + String(i) + ": ").c_str());
        m_config.addConfigInt("FiveZoneWidget", zoneWorkStart, &m_timeZones[i].m_workStart, zoneWorkStartDesc, false);
        m_config.setLiveUpdatable("FiveZoneWidget", zoneWorkStart);

        const char *zoneWorkEnd = strdup((String("5zoZoneWend") + String(i)).c_str());
        const char *zoneWorkEndDesc = strdup((i18nStr(t_5zoneWorkEndDesc) + " " + String(i) + ": ").c_str());
        m_config.addConfigInt("FiveZoneWidget", zoneWorkEnd, &m_timeZones[i].m_workEnd, zoneWorkEndDesc, false);
        m_config.setLiveUpdatable("FiveZoneWidget", zoneWorkEnd);
    }

    m_config.addOnChangeCallback("FiveZoneWidget", [this](const char *, const char *varName) {
        if (strcmp(varName, "showBizHours") == 0 ||
            strncmp(varName, "5zoZoneWstart", 13) == 0 ||
            strncmp(varName, "5zoZoneWend", 11) == 0) {
            m_dirtyOrbs = 0x1F;
            for (int i = 0; i < MAX_ZONES; i++) {
                m_timeZones[i].needsFullRedraw = true;
            }
            requestDraw();
        }
    });

    int clkFmt = m_config.getConfigInt("clockFormat", 0);
    m_format = (clkFmt == CLOCK_FORMAT_24_HOUR) ? 0 : 1;
    addButtonAction(BUTTON_OK, BTN_SHORT, "Display Mode", [this]() { changeFormat(); });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Business Hours", [this]() {
        m_showBizHours = !m_showBizHours;
        for (int i = 0; i < MAX_ZONES; i++) {
            m_timeZones[i].needsFullRedraw = true;
        }
        draw(true);
    });
    addButtonAction(BUTTON_OK, BTN_LONG, "Refresh Zones", [this]() { update(true); });
    m_timezoneLocation = trimWhitespace(m_config.getConfigString("timezoneLoc", m_timezoneLocation));

    for (int i = 0; i < MAX_ZONES; i++) {
        m_timeZones[i].locName = trimWhitespace(m_timeZones[i].locName);
        m_timeZones[i].tzInfo = trimWhitespace(m_timeZones[i].tzInfo);
        if (m_timeZones[i].locName.empty()) {
            m_timeZones[i].status = ZONE_EMPTY;
        } else if (m_timeZones[i].tzInfo.empty()) {
            m_timeZones[i].status = ZONE_INVALID;
        } else {
            m_timeZones[i].posixTz = TimezoneDb::lookupPosixTz(m_timeZones[i].tzInfo.c_str());
            m_timeZones[i].status = ZONE_UNINITIALIZED;
        }
    }
}

void FiveZoneWidget::resolveOfflineZones(bool force) {
    int localOffset = m_time->getTimeZoneOffset();
    time_t localEpoch = m_time->getUnixEpoch();
    if (localOffset == -1 || localEpoch <= 0) {
        return;
    }
    time_t utcEpoch = localEpoch - localOffset;
    unsigned long currentMinute = static_cast<unsigned long>(utcEpoch) / 60UL;
    bool anyChanged = false;

    for (int i = 0; i < MAX_ZONES; i++) {
        TimeZone &zone = m_timeZones[i];
        if (zone.status == ZONE_EMPTY || zone.status == ZONE_INVALID) {
            continue;
        }

        // Mirror GlobalTime directly when a zone uses the local timezone
        if (!m_timezoneLocation.empty() && zone.tzInfo == m_timezoneLocation) {
            if (!zone.hasValidOffset || zone.timeZoneOffset != localOffset || zone.status != ZONE_READY) {
                zone.timeZoneOffset = localOffset;
                zone.hasValidOffset = true;
                zone.status = ZONE_READY;
                zone.changed = true;
                anyChanged = true;
            }
            continue;
        }

        if (zone.posixTz == nullptr) {
            continue;
        }

        if (!zone.hasValidOffset || force || currentMinute != zone.lastPosixCheckMinute) {
            int newOffset = 0;
            if (TimezoneDb::computeOffsetSeconds(zone.posixTz, utcEpoch, newOffset)) {
                zone.lastPosixCheckMinute = currentMinute;
                if (!zone.hasValidOffset || zone.timeZoneOffset != newOffset || zone.status != ZONE_READY) {
                    zone.timeZoneOffset = newOffset;
                    zone.hasValidOffset = true;
                    zone.status = ZONE_READY;
                    zone.changed = true;
                    anyChanged = true;
                    Log.infoln("5ZoneWidget offline timezone %s offset=%d", zone.tzInfo.c_str(), newOffset);
                }
            }
        }
    }

    if (anyChanged) {
        requestDraw();
    }
}

void FiveZoneWidget::setup() {
    m_clockStampD = -1;
    for (int i = 0; i < MAX_ZONES; i++) {
        m_timeZones[i].needsFullRedraw = true;
    }
    resolveOfflineZones();
}

void FiveZoneWidget::requestZoneOffset(int8_t zoneIndex, bool highPriority) {
    TimeZone &zone = m_timeZones[zoneIndex];
    if (zone.tzInfo.empty()) {
        return;
    }

    // Reuse an already-loaded or in-flight request for the same timezone
    for (int i = 0; i < MAX_ZONES; i++) {
        if (i == zoneIndex) {
            continue;
        }
        if (m_timeZones[i].tzInfo == zone.tzInfo) {
            if (m_timeZones[i].status == ZONE_READY && m_timeZones[i].hasValidOffset) {
                zone.timeZoneOffset = m_timeZones[i].timeZoneOffset;
                zone.nextTimeZoneUpdate = m_timeZones[i].nextTimeZoneUpdate;
                zone.hasValidOffset = true;
                zone.status = ZONE_READY;
                zone.changed = true;
                return;
            }
            if (m_timeZones[i].status == ZONE_LOADING) {
                zone.status = ZONE_LOADING;
                zone.lastAttemptMillis = millis();
                return;
            }
        }
    }

    String tzInfoStr(zone.tzInfo.c_str());
    String encodedTz = tzInfoStr;
    encodedTz.replace(" ", "%20");
    String url = String(TIMEZONE_API_URL) + "?timeZone=" + encodedTz;

    auto task = TaskFactory::createHttpGetTask(url, [this, tzInfoStr](int httpCode, const String &response) {
        processResponse(tzInfoStr, httpCode, response);
    });

    if (TaskManager::getInstance()->addTask(std::move(task), highPriority)) {
        unsigned long now = millis();
        for (int i = 0; i < MAX_ZONES; i++) {
            if (m_timeZones[i].status != ZONE_EMPTY && m_timeZones[i].tzInfo == zone.tzInfo) {
                m_timeZones[i].status = ZONE_LOADING;
                m_timeZones[i].lastAttemptMillis = now;
            }
        }
        Log.traceln("5ZoneWidget queued timezone request: %s", tzInfoStr.c_str());
    } else {
        Log.warningln("5ZoneWidget failed to queue timezone request: %s", tzInfoStr.c_str());
    }
}

void FiveZoneWidget::processResponse(const String &tzInfo, int httpCode, const String &response) {
    if (httpCode == HTTP_CODE_OK) {
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, response);
        if (!error && !doc["currentUtcOffset"]["seconds"].isNull()) {
            int offset = doc["currentUtcOffset"]["seconds"].as<int>();
            unsigned long nextUpdate = 0;

            if (doc["hasDayLightSaving"].as<bool>()) {
                bool dstActive = doc["isDayLightSavingActive"].as<bool>();
                String dstTransition = dstActive
                                           ? doc["dstInterval"]["dstEnd"].as<String>()
                                           : doc["dstInterval"]["dstStart"].as<String>();

                if (dstTransition.length() >= 19 && dstTransition != "null") {
                    int yearVal = dstTransition.substring(0, 4).toInt();
                    if (yearVal >= 1970) {
                        tmElements_t tempTime;
                        tempTime.Year = yearVal - 1970;
                        tempTime.Month = dstTransition.substring(5, 7).toInt();
                        tempTime.Day = dstTransition.substring(8, 10).toInt();
                        tempTime.Hour = dstTransition.substring(11, 13).toInt();
                        tempTime.Minute = dstTransition.substring(14, 16).toInt();
                        tempTime.Second = dstTransition.substring(17, 19).toInt();
                        nextUpdate = makeTime(tempTime) + random(5 * 60); // Randomize update by 5 minutes to avoid flooding the API
                    }
                }
            }

            for (int i = 0; i < MAX_ZONES; i++) {
                if (m_timeZones[i].status != ZONE_EMPTY && m_timeZones[i].tzInfo == tzInfo.c_str()) {
                    m_timeZones[i].timeZoneOffset = offset;
                    m_timeZones[i].nextTimeZoneUpdate = nextUpdate;
                    m_timeZones[i].hasValidOffset = true;
                    m_timeZones[i].status = ZONE_READY;
                    m_timeZones[i].changed = true;
                }
            }
            requestDraw();
            Log.infoln("5ZoneWidget timezone %s offset=%d nextUpdate=%u", tzInfo.c_str(), offset, static_cast<unsigned int>(nextUpdate));
            return;
        } else {
            Log.warningln("5ZoneWidget deserialization error on timezone API response for %s", tzInfo.c_str());
        }
    } else {
        Log.warningln("5ZoneWidget failed to get timezone offset for %s (HTTP %d)", tzInfo.c_str(), httpCode);
    }

    ZoneStatus failStatus = (httpCode == HTTP_CODE_BAD_REQUEST || httpCode == HTTP_CODE_NOT_FOUND) ? ZONE_INVALID : ZONE_ERROR;
    unsigned long now = millis();
    for (int i = 0; i < MAX_ZONES; i++) {
        if (m_timeZones[i].status != ZONE_EMPTY && m_timeZones[i].tzInfo == tzInfo.c_str()) {
            m_timeZones[i].status = failStatus;
            m_timeZones[i].lastAttemptMillis = now;
            m_timeZones[i].changed = true;
        }
    }
    requestDraw();
}

void FiveZoneWidget::update(bool force) {
    resolveOfflineZones(force);

    int localOffset = m_time->getTimeZoneOffset();
    time_t localEpoch = m_time->getUnixEpoch();
    time_t utcEpoch = (localOffset != -1 && localEpoch > 0) ? (localEpoch - localOffset) : 0;
    unsigned long now = millis();

    for (int step = 0; step < MAX_ZONES; step++) {
        int i = force ? (MAX_ZONES - 1 - step) : step;
        TimeZone &zone = m_timeZones[i];
        if (zone.status == ZONE_EMPTY || zone.status == ZONE_INVALID) {
            continue;
        }

        // Local-mirror and offline-DB zones are resolved locally without HTTPS calls
        if ((!m_timezoneLocation.empty() && zone.tzInfo == m_timezoneLocation) || zone.posixTz != nullptr) {
            continue;
        }

        if (force && zone.status == ZONE_LOADING) {
            String encodedTz(zone.tzInfo.c_str());
            encodedTz.replace(" ", "%20");
            String url = String(TIMEZONE_API_URL) + "?timeZone=" + encodedTz;
            TaskManager::getInstance()->promoteTask(url);
            continue;
        }

        bool needsInitial = (zone.status == ZONE_UNINITIALIZED);
        bool needsRetry = (zone.status == ZONE_ERROR && (force || (now - zone.lastAttemptMillis >= FIVE_ZONE_RETRY_INTERVAL_MS)));
        bool needsDstUpdate = (zone.status == ZONE_READY && utcEpoch > 0 && zone.nextTimeZoneUpdate > 0 && static_cast<unsigned long>(utcEpoch) > zone.nextTimeZoneUpdate);
        bool needsForce = (force && zone.status != ZONE_LOADING);

        if (needsInitial || needsRetry || needsDstUpdate || needsForce) {
            requestZoneOffset(i, force);
        }
    }
}

void FiveZoneWidget::changeFormat() {
    m_format = (m_format + 1) % 3; // 0: 24h Digital, 1: 12h Digital, 2: Analog Watch Dial
    for (int i = 0; i < MAX_ZONES; i++) {
        m_timeZones[i].needsFullRedraw = true;
    }
    m_manager.clearAllScreens();
    draw(true);
}

int FiveZoneWidget::getClockStamp() {
    return m_time->getHour24() * 100 + m_time->getMinute();
}

void FiveZoneWidget::draw(bool force) {
    int clockStamp = getClockStamp();
    int localOffset = m_time->getTimeZoneOffset();
    bool minuteChanged = (clockStamp != m_clockStampD);
    bool localOffsetChanged = (localOffset != m_lastLocalOffset);

    if (force || minuteChanged || localOffsetChanged) {
        m_dirtyOrbs = 0x1F;
        m_clockStampD = clockStamp;
        m_lastLocalOffset = localOffset;
    }
    for (int i = 0; i < MAX_ZONES; i++) {
        if (m_timeZones[i].changed) {
            m_dirtyOrbs |= static_cast<uint8_t>(1u << i);
            m_timeZones[i].changed = false;
        }
    }

    if (m_dirtyOrbs == 0) {
        return;
    }

    m_manager.setFont(DEFAULT_FONT);
    for (int i = 0; i < MAX_ZONES; i++) {
        uint8_t bit = static_cast<uint8_t>(1u << i);
        if ((m_dirtyOrbs & bit) == 0) {
            continue;
        }
        m_dirtyOrbs &= static_cast<uint8_t>(~bit);
        displayZone(i, true);
        break; // Draw 1 orb per loop() pass so buttons & WebPortal stay responsive
    }
    if (m_dirtyOrbs != 0) {
        requestDraw();
    }
}

uint16_t FiveZoneWidget::getTimeOfDayColor(int hour24) const {
    if (hour24 >= 6 && hour24 < 9) {
        return 0xFD20; // Dawn: warm amber
    }
    if (hour24 >= 9 && hour24 < 18) {
        return TFT_SKYBLUE; // Daytime: crisp sky blue
    }
    if (hour24 >= 18 && hour24 < 21) {
        return 0xE390; // Dusk: sunset coral
    }
    return 0x3B9F; // Night: cool indigo/blue
}

void FiveZoneWidget::drawDayNightIcon(int cx, int cy, bool isDay) {
    if (isDay) {
        // Geometric sun: center disc + 8 short rays
        m_manager.fillCircle(cx, cy, 5, TFT_YELLOW);
        for (int i = 0; i < 8; i++) {
            float rad = i * 0.78539816f; // 45 deg
            int x0 = cx + static_cast<int>(roundf(cosf(rad) * 8.0f));
            int y0 = cy + static_cast<int>(roundf(sinf(rad) * 8.0f));
            int x1 = cx + static_cast<int>(roundf(cosf(rad) * 10.5f));
            int y1 = cy + static_cast<int>(roundf(sinf(rad) * 10.5f));
            m_manager.drawLine(x0, y0, x1, y1, TFT_YELLOW);
        }
    } else {
        // Geometric crescent moon
        m_manager.fillCircle(cx, cy, 7, 0xCE7F);
        m_manager.fillCircle(cx + 4, cy - 2, 6, m_backgroundColor);
    }
}

void FiveZoneWidget::drawDayProgressRing(int hour24, int minuteVal, uint16_t accentColor) {
    // 24h sun-arc ring: 0 deg = midnight (bottom), 90 = 6am (left), 180 = noon (top), 270 = 6pm (right)
    const uint16_t trackColor = 0x2104;
    m_manager.drawArc(ScreenCenterX, ScreenCenterY, 120, 115, 0, 360, trackColor, m_backgroundColor);
    int dayAngle = ((hour24 * 60 + minuteVal) * 360) / 1440;
    if (dayAngle > 0) {
        m_manager.drawArc(ScreenCenterX, ScreenCenterY, 120, 115, 0, dayAngle, accentColor, m_backgroundColor);
    }
}

void FiveZoneWidget::drawWatchHand(int cx, int cy, float angleDeg, int length, int halfWidth, uint16_t color) {
    // 0 deg = 12 o'clock (up), increasing clockwise
    float rad = (angleDeg - 90.0f) * 0.01745329f;
    float perp = rad + 1.5707963f;

    int tipX = cx + static_cast<int>(roundf(cosf(rad) * length));
    int tipY = cy + static_cast<int>(roundf(sinf(rad) * length));
    int tailX = cx - static_cast<int>(roundf(cosf(rad) * 10.0f));
    int tailY = cy - static_cast<int>(roundf(sinf(rad) * 10.0f));
    int leftX = cx + static_cast<int>(roundf(cosf(perp) * halfWidth));
    int leftY = cy + static_cast<int>(roundf(sinf(perp) * halfWidth));
    int rightX = cx - static_cast<int>(roundf(cosf(perp) * halfWidth));
    int rightY = cy - static_cast<int>(roundf(sinf(perp) * halfWidth));

    m_manager.fillTriangle(leftX, leftY, rightX, rightY, tipX, tipY, color);
    m_manager.fillTriangle(leftX, leftY, rightX, rightY, tailX, tailY, color);
}

void FiveZoneWidget::displayAnalogZone(TimeZone &zone, time_t zoneEpoch, int localDay, int zoneDiff, uint16_t accentColor, uint16_t textColor, const String &relOffsetStr, const String &dateDiff) {
    int lv_hour = hour(zoneEpoch);
    int lv_minute = minute(zoneEpoch);
    bool isDay = (lv_hour >= 6 && lv_hour < 19);

    m_manager.fillScreen(m_backgroundColor);
    drawDayProgressRing(lv_hour, lv_minute, accentColor);

    // 12 hour tick marks around bezel
    for (int h = 0; h < 12; h++) {
        float rad = (h * 30.0f - 90.0f) * 0.01745329f;
        bool major = (h % 3 == 0);
        int rOuter = 110;
        int rInner = major ? 96 : 102;
        int x0 = ScreenCenterX + static_cast<int>(roundf(cosf(rad) * rInner));
        int y0 = ScreenCenterY + static_cast<int>(roundf(sinf(rad) * rInner));
        int x1 = ScreenCenterX + static_cast<int>(roundf(cosf(rad) * rOuter));
        int y1 = ScreenCenterY + static_cast<int>(roundf(sinf(rad) * rOuter));
        m_manager.drawLine(x0, y0, x1, y1, major ? TFT_WHITE : TFT_DARKGREY);
    }

    // Sun/Moon icon + City name in upper dial
    drawDayNightIcon(ScreenCenterX, 42, isDay);
    m_manager.setFontColor(TFT_LIGHTGREY, m_backgroundColor);
    m_manager.drawString(zone.locName.c_str(), ScreenCenterX, 66, 15, Align::MiddleCenter);

    // Date / AM-PM and relative offset in lower dial
    static const char *kShortDays[] = {"", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    int wd = weekday(zoneEpoch);
    String ampm = (lv_hour < 12) ? "AM" : "PM";
    String subLine = String(kShortDays[(wd >= 1 && wd <= 7) ? wd : 0]) + " " + String(day(zoneEpoch)) + " " + ampm;
    m_manager.setFontColor(TFT_LIGHTGREY, m_backgroundColor);
    m_manager.drawString(subLine, ScreenCenterX, 166, 13, Align::MiddleCenter);

    String bottomLine = relOffsetStr;
    if (dateDiff.length() > 0) {
        bottomLine += " (" + dateDiff + ")";
    }
    m_manager.setFontColor(zone.status == ZONE_ERROR ? TFT_RED : accentColor, m_backgroundColor);
    m_manager.drawString(bottomLine, ScreenCenterX, 186, 13, Align::MiddleCenter);

    // Hour and minute hands
    float hourAngle = ((lv_hour % 12) + lv_minute / 60.0f) * 30.0f;
    float minAngle = lv_minute * 6.0f;
    drawWatchHand(ScreenCenterX, ScreenCenterY, hourAngle, 52, 4, textColor);
    drawWatchHand(ScreenCenterX, ScreenCenterY, minAngle, 78, 3, accentColor);

    // Center hub
    m_manager.fillCircle(ScreenCenterX, ScreenCenterY, 6, accentColor);
    m_manager.fillCircle(ScreenCenterX, ScreenCenterY, 2, m_backgroundColor);
}

void FiveZoneWidget::displayZone(int8_t displayIndex, bool force) {
    TimeZone &zone = m_timeZones[displayIndex];
    m_manager.selectScreen(displayIndex);

    if (zone.status == ZONE_EMPTY) {
        if (force) {
            m_manager.fillScreen(m_backgroundColor);
        }
        return;
    }

    bool localTimeReady = (m_time->getTimeZoneOffset() != -1 && m_time->getUnixEpoch() > 0);
    if (zone.status == ZONE_INVALID) {
        m_manager.fillScreen(m_backgroundColor);
        m_manager.setFontColor(TFT_RED, m_backgroundColor);
        m_manager.drawCentreString(i18nStr(t_invalid), ScreenCenterX, ScreenCenterY - 30, 16);
        m_manager.drawCentreString(zone.locName.c_str(), ScreenCenterX, ScreenCenterY, 16);
        zone.needsFullRedraw = true;
        return;
    }

    if (zone.status == ZONE_ERROR && !zone.hasValidOffset) {
        m_manager.fillScreen(m_backgroundColor);
        m_manager.setFontColor(TFT_RED, m_backgroundColor);
        m_manager.drawCentreString(i18nStr(t_error), ScreenCenterX, ScreenCenterY - 30, 16);
        m_manager.drawCentreString(zone.locName.c_str(), ScreenCenterX, ScreenCenterY, 16);
        zone.needsFullRedraw = true;
        return;
    }

    if (!zone.hasValidOffset || !localTimeReady) {
        m_manager.fillScreen(m_backgroundColor);
        m_manager.setFontColor(TFT_BLUE, m_backgroundColor);
        m_manager.drawCentreString(i18nStr(t_loadingData), ScreenCenterX, ScreenCenterY - 30, 16);
        m_manager.drawCentreString(zone.locName.c_str(), ScreenCenterX, ScreenCenterY, 16);
        zone.needsFullRedraw = true;
        return;
    }

    // Compute local & target zone time
    m_localTimeZone.locName = "Local Time";
    m_localTimeZone.timeZoneOffset = m_time->getTimeZoneOffset();
    m_unixEpoch = m_time->getUnixEpoch();

    time_t lv_unixEpoch = m_unixEpoch + zone.timeZoneOffset - m_localTimeZone.timeZoneOffset;
    int lv_hour = hour(lv_unixEpoch);
    int lv_minute = minute(lv_unixEpoch);
    int lv_day = day(lv_unixEpoch);
    int lv_month = month(lv_unixEpoch);
    int lv_weekday = weekday(lv_unixEpoch);

    // Determine time-of-day accent color and text color
    uint16_t accentColor = getTimeOfDayColor(lv_hour);
    uint16_t textColor = TFT_WHITE;
    if (m_showBizHours) {
        int workStart = constrain(zone.m_workStart, 0, 23);
        int workEnd = constrain(zone.m_workEnd, 0, 24);
        bool inWorkHours = false;
        if (workStart < workEnd) {
            inWorkHours = (lv_hour >= workStart && lv_hour < workEnd);
        } else if (workStart > workEnd) {
            // Overnight shift (e.g., 22:00 - 06:00)
            inWorkHours = (lv_hour >= workStart || lv_hour < workEnd);
        } else {
            inWorkHours = true;
        }
        if (isWeekend(lv_weekday)) {
            textColor = m_weekendColor;
        } else if (!inWorkHours) {
            textColor = m_afterWorkColour;
        } else {
            textColor = m_manager.color565(46, 220, 122); // In business hours: emerald green
        }
    }

    // Relative offset string (e.g., "+2h", "-5h", "+12:30", "Local")
    int lv_zoneDiff = zone.timeZoneOffset - m_localTimeZone.timeZoneOffset;
    String relOffsetStr;
    if (lv_zoneDiff == 0) {
        relOffsetStr = "Local";
    } else {
        int absDiff = abs(lv_zoneDiff);
        int diffH = absDiff / 3600;
        int diffM = (absDiff / 60) % 60;
        relOffsetStr = (lv_zoneDiff > 0 ? "+" : "-") + String(diffH);
        if (diffM > 0) {
            relOffsetStr += ":" + String(diffM < 10 ? "0" : "") + String(diffM);
        } else {
            relOffsetStr += "h";
        }
    }

    // UTC offset string (e.g., "UTC", "UTC-7", "UTC+5:30")
    String utcStr = "UTC";
    if (zone.timeZoneOffset != 0) {
        int absUtc = abs(zone.timeZoneOffset);
        int utcH = absUtc / 3600;
        int utcM = (absUtc / 60) % 60;
        utcStr += (zone.timeZoneOffset > 0 ? "+" : "-") + String(utcH);
        if (utcM > 0) {
            utcStr += ":" + String(utcM < 10 ? "0" : "") + String(utcM);
        }
    }

    // Date-line indicator
    String lv_dateIndicator = "";
    int lv_localDay = m_time->getDay();
    if (lv_localDay != lv_day) {
        lv_dateIndicator = (lv_unixEpoch > m_unixEpoch) ? "+1d" : "-1d";
    }

    // Analog watch face mode
    if (m_format == 2) {
        zone.needsFullRedraw = false;
        zone.m_zoneDiff = lv_zoneDiff;
        displayAnalogZone(zone, lv_unixEpoch, lv_localDay, lv_zoneDiff, accentColor, textColor, relOffsetStr, lv_dateIndicator);
        return;
    }

    // Digital modes (0 = 24h, 1 = 12h)
    bool isDay = (lv_hour >= 6 && lv_hour < 19);
    m_manager.fillScreen(m_backgroundColor);
    zone.needsFullRedraw = false;
    zone.m_zoneDiff = lv_zoneDiff;

    // Outer 24-hour progress ring
    drawDayProgressRing(lv_hour, lv_minute, accentColor);

    // Top sun/moon icon + city name
    drawDayNightIcon(ScreenCenterX, 28, isDay);
    m_manager.setFontColor(TFT_WHITE, m_backgroundColor);
    m_manager.drawString(zone.locName.c_str(), ScreenCenterX, 54, 19, Align::MiddleCenter);

    // Big time readout (HHMM)
    int dispH = (m_format == 0) ? lv_hour : hourFormat12(lv_unixEpoch);
    String displayHour = ((dispH < 10) ? "0" : "") + String(dispH);
    String minuteStr = ((lv_minute < 10) ? "0" : "") + String(lv_minute);
    String displayTime = displayHour + minuteStr;

    int timeY = (m_format == 1) ? 100 : 112;
    unsigned int timeFontSize = (m_format == 1) ? 58 : 62;
    m_manager.setFontColor(textColor, m_backgroundColor);
    m_manager.drawString(displayTime, ScreenCenterX, timeY, timeFontSize, Align::MiddleCenter);

    // Clear AM/PM indicator in 12h mode
    if (m_format == 1) {
        String ampm = (lv_hour < 12) ? "AM" : "PM";
        m_manager.setFontColor(accentColor, m_backgroundColor);
        m_manager.drawString(ampm, ScreenCenterX, 143, 16, Align::MiddleCenter);
    }

    // Weekday + Short Date
    static const char *kShortDays[] = {"", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *kShortMonths[] = {"", "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    String dateLine = String(kShortDays[(lv_weekday >= 1 && lv_weekday <= 7) ? lv_weekday : 0]) + " " +
                      String(kShortMonths[(lv_month >= 1 && lv_month <= 12) ? lv_month : 0]) + " " +
                      String(lv_day);
    m_manager.setFontColor(TFT_LIGHTGREY, m_backgroundColor);
    m_manager.drawString(dateLine, ScreenCenterX, (m_format == 1) ? 166 : 156, 15, Align::MiddleCenter);

    // Relative offset + highlighted +1d/-1d badge
    String offsetLine = relOffsetStr;
    if (lv_dateIndicator.length() > 0) {
        offsetLine += "  " + lv_dateIndicator;
    }
    uint16_t offsetColor = (zone.status == ZONE_ERROR) ? TFT_RED : accentColor;
    m_manager.setFontColor(offsetColor, m_backgroundColor);
    m_manager.drawString(offsetLine, ScreenCenterX, (m_format == 1) ? 188 : 184, (m_format == 1) ? 15 : 16, Align::MiddleCenter);

    // Compact UTC offset at bottom
    m_manager.setFontColor(TFT_DARKGREY, m_backgroundColor);
    m_manager.drawString(utcStr, ScreenCenterX, 209, 12, Align::MiddleCenter);
}

String FiveZoneWidget ::getName() {
    return "5 Zone Clock";
}
