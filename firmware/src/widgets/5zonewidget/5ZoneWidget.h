#ifndef FIVE_ZONE_WIDGET_H
#define FIVE_ZONE_WIDGET_H

#include "GlobalTime.h"
#include "Widget.h"
#include "config_helper.h"

#define MAX_ZONES 5
#define FIVE_ZONE_RETRY_INTERVAL_MS 60000UL

// Working hours configuration (default if not specified in config.h)
#define DEFAULT_WORK_HOUR_START 9 // 9 AM
#define DEFAULT_WORK_HOUR_END 17 // 5 PM

// Colors for different states
#define BG_COLOR TFT_BLACK
#define WORK_FG_COLOR TFT_WHITE
#define AFTER_FG_COLOR TFT_RED
#define WEEKEND_FG_COLOR TFT_YELLOW
#define BEFORE_LOCAL_TZ TFT_RED
#define SAME_LOCAL_TZ TFT_BLACK
#define AFTER_LOCAL_TZ TFT_GREEN

enum ZoneStatus {
    ZONE_EMPTY,
    ZONE_UNINITIALIZED,
    ZONE_LOADING,
    ZONE_READY,
    ZONE_INVALID,
    ZONE_ERROR
};

struct TimeZone {
    std::string locName = "";
    std::string tzInfo = "";
    const char *posixTz = nullptr;
    unsigned long lastPosixCheckMinute = 0;
    int timeZoneOffset = -1;
    unsigned long nextTimeZoneUpdate = 0;
    unsigned long lastAttemptMillis = 0;
    ZoneStatus status = ZONE_EMPTY;
    bool hasValidOffset = false;
    bool changed = false;
    bool needsFullRedraw = true;
    int m_workStart = DEFAULT_WORK_HOUR_START; // Work start hour for this zone
    int m_workEnd = DEFAULT_WORK_HOUR_END; // Work end hour for this zone
    String m_lastDateIndicator = "x";
    String m_lastDisplayAM = "x";
    int m_zoneDiff = -99;
};

class FiveZoneWidget : public Widget {
public:
    FiveZoneWidget(ScreenManager &manager, ConfigManager &config);
    void setup() override;
    void update(bool force = false) override;
    void draw(bool force = false) override;
    String getName() override;

private:
    int getClockStamp();
    void resolveOfflineZones(bool force = false);
    void requestZoneOffset(int8_t zoneIndex, bool highPriority = false);
    void processResponse(const String &tzInfo, int httpCode, const String &response);
    void displayZone(int8_t displayIndex, bool force);
    void displayAnalogZone(TimeZone &zone, time_t zoneEpoch, int localDay, int zoneDiff, uint16_t accentColor, uint16_t textColor, const String &relOffsetStr, const String &dateDiff);
    uint16_t getTimeOfDayColor(int hour24) const;
    void drawDayNightIcon(int cx, int cy, bool isDay);
    void drawDayProgressRing(int hour24, int minuteVal, uint16_t accentColor);
    void drawWatchHand(int cx, int cy, float angleDeg, int length, int halfWidth, uint16_t color);
    bool isWeekend(int weekday) { return weekday == 1 || weekday == 7; }
    void changeFormat();

    TimeZone m_timeZones[MAX_ZONES];
    TimeZone m_localTimeZone;
    GlobalTime *m_time;
    time_t m_unixEpoch = 0;
    int m_clockStampD = -1;
    int m_lastLocalOffset = -1;
    uint16_t m_backgroundColor = BG_COLOR;
    uint16_t m_foregroundColor = WORK_FG_COLOR;
    uint16_t m_workColour = WORK_FG_COLOR;
    uint16_t m_afterWorkColour = AFTER_FG_COLOR;
    uint16_t m_weekendColor = WEEKEND_FG_COLOR;
    uint16_t m_beforeLocalTzColour = BEFORE_LOCAL_TZ;
    uint16_t m_sameLocalTzColour = SAME_LOCAL_TZ;
    uint16_t m_afterLocalTzColour = AFTER_LOCAL_TZ;

    std::string m_timezoneLocation = TIMEZONE_API_LOCATION;
    int m_format = CLOCK_FORMAT;
    bool m_showBizHours = false;
    uint8_t m_dirtyOrbs = 0;
};

#endif // FIVE_ZONE_WIDGET_H
