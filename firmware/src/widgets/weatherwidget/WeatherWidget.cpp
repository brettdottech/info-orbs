// TODO:
// 1
// factor out a selectDisplay that selects the dispay and returns the workable object,
// so we don't have this select, getDisplay crap all over the place
// 2
// make high/low an enum, if we even keep it (I strongly suggest just switching back
// and forth between high and low every 10 seconds or something)
// 3
// factor out the text wrapping (there's a utils for that already, if that doesn't work, why not?)

#include "WeatherWidget.h"
#include "WeatherTranslations.h"
#include "feeds/OpenWeatherMapFeed.h"
#include "feeds/TempestFeed.h"
#include "feeds/VisualCrossingFeed.h"
#include "icons.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>
#include <cmath>

WeatherWidget::WeatherWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config),
      m_drawTimer(addDrawRefreshFrequency(WEATHER_DRAW_DELAY)),
      m_updateTimer(addUpdateRefreshFrequency(WEATHER_UPDATE_DELAY)) {
    m_enabled = (INCLUDE_WEATHER == WIDGET_ON);
    m_config.addConfigBool("WeatherWidget", "weatherEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigComboBox("WeatherWidget", "weatherFeed", &m_feedType, t_weatherFeeds, t_weatherFeed);
    weatherFeed = createWeatherFeed();
    if (weatherFeed) {
        weatherFeed->setupConfig(config); // allow feed to add its own config
    } else {
        Log.errorln("No weather feed enabled in configuration");
    }
    m_config.addConfigBool("WeatherWidget", "weatherAutoCyc", &m_autoCycleForecast, t_weatherAutoCycle);
    m_config.addConfigInt("WeatherWidget", "weatherCycSec", &m_forecastCycleSec, t_weatherCycleSec);
    m_config.setLiveUpdatable("WeatherWidget", "weatherAutoCyc");
    m_config.setLiveUpdatable("WeatherWidget", "weatherCycSec");
    m_config.addOnChangeCallback("WeatherWidget", [this](const char *, const char *varName) {
        if (strcmp(varName, "weatherAutoCyc") == 0 || strcmp(varName, "weatherCycSec") == 0) {
            if (m_forecastCycleSec <= 0) {
                m_forecastCycleSec = 15;
            }
            m_lastModeCycleMs = millis();
        }
    });
    m_config.addConfigComboBox("WeatherWidget", "weatherUnits", &m_weatherUnits, t_temperatureUnits, t_temperatureUnit, true);
    m_config.addConfigComboBox("WeatherWidget", "weatherScrMode", &m_screenMode, t_screenModes, t_screenMode, true);
    Log.noticeln("WeatherWidget initialized, mode=%d", m_screenMode);
    m_mode = MODE_TEMPS;
    addButtonAction(BUTTON_OK, BTN_SHORT, "Forecast View", [this]() { changeMode(); });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Refresh", [this]() { update(true); });
}

WeatherWidget::~WeatherWidget() {
    delete weatherFeed;
}

WeatherFeed *WeatherWidget::createWeatherFeed() {
    int weatherUnits = m_config.getConfigInt("weatherUnits", m_weatherUnits);

    switch (m_feedType) {
    case WEATHER_FEED_OPENWEATHERMAP:
        return new OpenWeatherMapFeed(WEATHER_OPENWEATHERMAP_API_KEY, weatherUnits);
    case WEATHER_FEED_TEMPEST:
        return new TempestFeed(WEATHER_TEMPEST_API_KEY, weatherUnits);
    case WEATHER_FEED_VISUALCROSSING:
    default:
        return new VisualCrossingFeed(WEATHER_VISUALCROSSING_API_KEY, weatherUnits);
    }
}

void WeatherWidget::changeMode() {
    m_mode = (m_mode + 1) % 3;
    m_lastModeCycleMs = millis();
    threeDayWeather(4);
}

void WeatherWidget::setup() {
    m_time = GlobalTime::getInstance();
    configureColors();
}

void WeatherWidget::draw(bool force) {
    m_manager.setFont(DEFAULT_FONT);
    m_time->updateTime();
    int clockStamp = getClockStamp();

    if (force || model.isChanged()) {
        m_dirtyOrbs = 0x1F;
        m_clockStamp = clockStamp;
        model.setChangedStatus(false);
        if (force) {
            m_lastModeCycleMs = millis();
            resetTimer(m_drawTimer); // Reset only on forced draw
        }
    } else {
        if (clockStamp != m_clockStamp) {
            m_dirtyOrbs |= static_cast<uint8_t>(1u << 0);
            m_clockStamp = clockStamp;
        }
        if (m_autoCycleForecast && m_forecastCycleSec > 0 &&
            (millis() - m_lastModeCycleMs >= static_cast<unsigned long>(m_forecastCycleSec) * 1000UL)) {
            m_mode = (m_mode + 1) % 3;
            m_lastModeCycleMs = millis();
            m_dirtyOrbs |= static_cast<uint8_t>(1u << 4);
        }
    }

    if (m_dirtyOrbs != 0) {
        for (int orb = 0; orb < NUM_SCREENS; orb++) {
            uint8_t bit = static_cast<uint8_t>(1u << orb);
            if ((m_dirtyOrbs & bit) == 0) {
                continue;
            }
            m_dirtyOrbs &= static_cast<uint8_t>(~bit);
            switch (orb) {
            case 0:
                displayClock(0);
                break;
            case 1:
                weatherText(1);
                break;
            case 2:
                drawWeatherIcon(2, model.getCurrentIcon(), 0, 0, 1);
                break;
            case 3:
                singleWeatherDeg(3);
                break;
            case 4:
                threeDayWeather(4);
                break;
            }
            break; // Draw 1 orb per loop() pass so buttons & WebPortal stay responsive
        }
        if (m_dirtyOrbs != 0) {
            requestDraw();
        }
    }
}

void WeatherWidget::update(bool force) {
    if (!weatherFeed) {
        return;
    }
    m_lastUpdateAttemptMs = millis();
    bool queued = weatherFeed->getWeatherData(model, force);
    if (force && queued) {
        resetTimer(m_updateTimer); // Reset timer after forced update
    }
}

bool WeatherWidget::isItTimeToUpdate() {
    if (Widget::isItTimeToUpdate()) {
        return true;
    }
    // Fast self-healing retry if initial weather fetch failed (empty icon)
    if (model.getCurrentIcon().isEmpty() && (millis() - m_lastUpdateAttemptMs >= 30000UL)) {
        Log.infoln("WeatherWidget retrying missing weather data");
        return true;
    }
    return false;
}

bool WeatherWidget::isItTimeToDraw() {
    if (m_autoCycleForecast && m_forecastCycleSec > 0 &&
        (millis() - m_lastModeCycleMs >= static_cast<unsigned long>(m_forecastCycleSec) * 1000UL)) {
        return true;
    }
    return model.isChanged() || Widget::isItTimeToDraw();
}

void WeatherWidget::displayClock(int displayIndex) {
    const int clockY = 120;
    const int dayOfWeekY = 190;
    const int dateY = 50;

    m_manager.selectScreen(displayIndex);
    m_manager.fillScreen(m_backgroundColor);
    m_manager.setFontColor(m_foregroundColor);

    m_manager.drawCentreString(m_time->getDayAndMonth(), centre, dateY, 18);
    const String weekDay = m_time->getWeekday();
    m_manager.drawCentreString(weekDay, centre, dayOfWeekY, 22);

    m_manager.drawString(m_time->getHourPadded(), centre - 10, clockY, 66, Align::MiddleRight);
    m_manager.drawString(":", centre, clockY, 66, Align::MiddleCenter);
    m_manager.drawString(m_time->getMinutePadded(), centre + 10, clockY, 66, Align::MiddleLeft);

    drawSunArc(displayIndex);
}

void WeatherWidget::drawSunArc(int displayIndex) {
    if (!model.hasSunTimes() || m_time->getUnixEpoch() <= 0) {
        return;
    }
    time_t utcNow = m_time->getUnixEpoch() - m_time->getTimeZoneOffset();
    time_t sunrise = model.getSunrise();
    time_t sunset = model.getSunset();

    bool isDay = (utcNow >= sunrise && utcNow <= sunset);
    float progress = 0.0f;
    if (isDay) {
        progress = static_cast<float>(utcNow - sunrise) / static_cast<float>(sunset - sunrise);
    } else {
        long dayLen = static_cast<long>(sunset - sunrise);
        long nightLen = 86400L - dayLen;
        if (nightLen <= 0) {
            nightLen = 43200L;
        }
        long elapsed = (utcNow > sunset) ? static_cast<long>(utcNow - sunset) : static_cast<long>(utcNow + 86400L - sunset);
        progress = static_cast<float>(elapsed) / static_cast<float>(nightLen);
    }
    if (progress < 0.0f)
        progress = 0.0f;
    if (progress > 1.0f)
        progress = 1.0f;

    uint16_t trackColor = (m_screenMode == Light) ? m_manager.color565(210, 210, 210) : m_manager.color565(45, 45, 52);
    uint16_t arcColor = isDay ? m_manager.color565(255, 167, 38) : m_manager.color565(92, 138, 224);
    uint16_t dotColor = isDay ? m_manager.color565(255, 224, 64) : m_manager.color565(180, 210, 255);

    const uint32_t startDeg = 90;
    const uint32_t endDeg = 270;
    uint32_t curDeg = startDeg + static_cast<uint32_t>(roundf(progress * 180.0f));

    m_manager.selectScreen(displayIndex);
    m_manager.drawSmoothArc(centre, centre, 114, 109, startDeg, endDeg, trackColor, m_backgroundColor, true);
    if (curDeg > startDeg) {
        m_manager.drawSmoothArc(centre, centre, 114, 109, startDeg, curDeg, arcColor, m_backgroundColor, true);
    }

    float rad = static_cast<float>(curDeg) * (static_cast<float>(M_PI) / 180.0f);
    int dotX = centre - static_cast<int>(roundf(111.5f * sinf(rad)));
    int dotY = centre + static_cast<int>(roundf(111.5f * cosf(rad)));
    m_manager.fillCircle(dotX, dotY, 5, m_backgroundColor);
    m_manager.fillCircle(dotX, dotY, 3, dotColor);
}

// Write an image to the screen from a hex array.
// scale of the image (1=full size, then multiples of 2 to scale down)
// getting the byte array size is very annoying as it's computed on compile, so you can't do it dynamically.
void WeatherWidget::showJPG(int displayIndex, int x, int y, const byte jpgData[], int jpgDataSize, int scale) {
    m_manager.selectScreen(displayIndex);

    TJpgDec.setJpgScale(scale);
    uint16_t w = 0, h = 0;
    TJpgDec.getJpgSize(&w, &h, jpgData, jpgDataSize);
    TJpgDec.drawJpg(x, y, jpgData, jpgDataSize);
}

// Take the text output from the weather API and map it to a icon/byte array, then display it
void WeatherWidget::drawWeatherIcon(int displayIndex, const String &condition, int x, int y, int scale) {
    const byte *iconStart = NULL;
    const byte *iconEnd = NULL;

    if (condition == "partly-cloudy-night") {
        iconStart = m_screenMode == Light ? moonCloudW_start : moonCloudB_start;
        iconEnd = m_screenMode == Light ? moonCloudW_end : moonCloudB_end;
    } else if (condition == "partly-cloudy-day") {
        iconStart = m_screenMode == Light ? sunCloudsW_start : sunCloudsB_start;
        iconEnd = m_screenMode == Light ? sunCloudsW_end : sunCloudsB_end;
    } else if (condition == "clear-day") {
        iconStart = m_screenMode == Light ? sunW_start : sunB_start;
        iconEnd = m_screenMode == Light ? sunW_end : sunB_end;
    } else if (condition == "clear-night") {
        iconStart = m_screenMode == Light ? moonW_start : moonB_start;
        iconEnd = m_screenMode == Light ? moonW_end : moonB_end;
    } else if (condition == "snow") {
        iconStart = m_screenMode == Light ? snowW_start : snowB_start;
        iconEnd = m_screenMode == Light ? snowW_end : snowB_end;
    } else if (condition == "rain") {
        iconStart = m_screenMode == Light ? rainW_start : rainB_start;
        iconEnd = m_screenMode == Light ? rainW_end : rainB_end;
    } else if (condition == "fog" || condition == "wind" || condition == "cloudy") {
        iconStart = m_screenMode == Light ? cloudsW_start : cloudsB_start;
        iconEnd = m_screenMode == Light ? cloudsW_end : cloudsB_end;
    } else {
        Log.warningln("Unknown weather icon: %s", condition.c_str());
    }

    const int size = iconEnd - iconStart;
    if (iconStart != NULL && size > 0) {
        showJPG(displayIndex, x, y, iconStart, size, scale);
    } else if (scale == 1) {
        m_manager.selectScreen(displayIndex);
        m_manager.fillScreen(m_backgroundColor);
    }
}

// Displays the current temperature on a single screen.
// doesn't round deg, just removes all text after the decimal
void WeatherWidget::singleWeatherDeg(int displayIndex) {
    m_manager.selectScreen(displayIndex);
    m_manager.fillScreen(m_backgroundColor);
    drawTempRangeArc(displayIndex);
    m_manager.setFontColor(m_foregroundColor);
    m_manager.setBackgroundColor(m_backgroundColor);
    m_manager.drawCentreString(model.getCurrentTemperature(0), centre, 94, 86);

    // No glaring white chunks in Dark mode
    if (m_screenMode == Light) {
        m_manager.fillRect(0, 150, 240, 90, m_foregroundColor);
        m_manager.fillRect(centre - 1, 150, 2, 90, m_backgroundColor);
    }

    int fontSize = 22;
    m_manager.setFontColor(m_invertedForegroundColor);
    m_manager.setBackgroundColor(m_invertedBackgroundColor);
    m_manager.drawCentreString("High", 80, 170, fontSize);
    m_manager.drawCentreString("Low", 160, 170, fontSize);
    m_manager.drawCentreString(model.getTodayHigh(0), 80, 210, fontSize);
    m_manager.drawCentreString(model.getTodayLow(0), 160, 210, fontSize);
    m_manager.setFontColor(m_foregroundColor);
    m_manager.setBackgroundColor(m_backgroundColor);
}

void WeatherWidget::drawTempRangeArc(int displayIndex) {
    float low = model.getTodayLow();
    float high = model.getTodayHigh();
    float cur = model.getCurrentTemperature();
    if (high <= low) {
        return;
    }

    float t = (cur - low) / (high - low);
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;

    uint16_t coolColor = m_manager.color565(41, 182, 246);
    uint16_t midColor = m_manager.color565(255, 183, 77);
    uint16_t warmColor = m_manager.color565(255, 82, 82);

    m_manager.selectScreen(displayIndex);
    m_manager.drawSmoothArc(centre, centre, 114, 108, 110, 156, coolColor, m_backgroundColor, true);
    m_manager.drawSmoothArc(centre, centre, 114, 108, 156, 204, midColor, m_backgroundColor, false);
    m_manager.drawSmoothArc(centre, centre, 114, 108, 204, 250, warmColor, m_backgroundColor, true);

    float deg = 110.0f + t * 140.0f;
    float rad = deg * (static_cast<float>(M_PI) / 180.0f);
    int mx = centre - static_cast<int>(roundf(111.0f * sinf(rad)));
    int my = centre + static_cast<int>(roundf(111.0f * cosf(rad)));
    m_manager.fillCircle(mx, my, 6, m_backgroundColor);
    m_manager.fillCircle(mx, my, 4, m_foregroundColor);
}

// Display the user's current city and the text description of the weather
void WeatherWidget::weatherText(int displayIndex) {
    m_manager.selectScreen(displayIndex);

    String messageArr[MAX_WRAPPED_LINES];
    Utils::getWrappedLines(messageArr, model.getCurrentText(), 24);

    m_manager.fillScreen(m_backgroundColor);
    String cityName = model.getCityName();
    int commaIdx = cityName.indexOf(',');
    if (commaIdx != -1) {
        cityName.remove(commaIdx);
    }

    m_manager.setFontColor(m_foregroundColor);
    m_manager.drawFittedString(cityName, centre, 64, 190, 46, Align::MiddleCenter);

    bool showWind = model.hasWind();
    int maxLines = showWind ? 3 : 4;
    auto y = showWind ? 108 : 118;
    for (auto i = 0; i < maxLines; i++) {
        m_manager.drawCentreString(messageArr[i], centre, y, 15);
        y += 23;
    }

    if (showWind) {
        drawWindCompass(displayIndex, 76, 196);
    }
}

void WeatherWidget::drawWindCompass(int displayIndex, int cx, int cy) {
    float deg = model.getWindDeg();
    float spd = model.getWindSpeed();
    while (deg < 0.0f)
        deg += 360.0f;
    while (deg >= 360.0f)
        deg -= 360.0f;

    static const char *const kCardinals[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int idx = static_cast<int>(floorf((deg + 22.5f) / 45.0f)) % 8;

    uint16_t ringColor = (m_screenMode == Light) ? m_manager.color565(140, 140, 140) : m_manager.color565(90, 95, 105);
    uint16_t arrowColor = m_manager.color565(31, 163, 236);

    m_manager.selectScreen(displayIndex);
    m_manager.drawCircle(cx, cy, 16, ringColor);
    // Subtle North indicator at top of compass ring
    m_manager.fillCircle(cx, cy - 16, 2, ringColor);

    float rad = deg * (static_cast<float>(M_PI) / 180.0f);
    int tipX = cx + static_cast<int>(roundf(12.0f * sinf(rad)));
    int tipY = cy - static_cast<int>(roundf(12.0f * cosf(rad)));
    int leftX = cx + static_cast<int>(roundf(9.0f * sinf(rad + 2.45f)));
    int leftY = cy - static_cast<int>(roundf(9.0f * cosf(rad + 2.45f)));
    int rightX = cx + static_cast<int>(roundf(9.0f * sinf(rad - 2.45f)));
    int rightY = cy - static_cast<int>(roundf(9.0f * cosf(rad - 2.45f)));
    m_manager.fillTriangle(tipX, tipY, leftX, leftY, rightX, rightY, arrowColor);

    String windLabel = String(static_cast<int>(roundf(spd))) + (m_weatherUnits == 0 ? " km/h " : " mph ") + kCardinals[idx];
    m_manager.setFontColor(m_foregroundColor);
    m_manager.setBackgroundColor(m_backgroundColor);
    m_manager.drawString(windLabel, cx + 24, cy, 15, Align::MiddleLeft);
}

// Displays the next 3 days' weather forecast (High/Low temps or Precipitation chance)
void WeatherWidget::threeDayWeather(int displayIndex) {
    const int days = 3;
    const int columnSize = 74;

    m_manager.selectScreen(displayIndex);
    m_manager.fillScreen(m_backgroundColor);
    m_manager.setBackgroundColor(m_backgroundColor);

    uint16_t highColor = (m_screenMode == Light) ? m_manager.color565(205, 65, 20) : m_manager.color565(255, 160, 80);
    uint16_t lowColor = (m_screenMode == Light) ? m_manager.color565(20, 115, 205) : m_manager.color565(90, 195, 255);
    uint16_t rainColor = (m_screenMode == Light) ? m_manager.color565(20, 115, 210) : m_manager.color565(75, 185, 255);
    uint16_t mutedColor = (m_screenMode == Light) ? m_manager.color565(115, 120, 130) : m_manager.color565(135, 140, 150);
    uint16_t dividerColor = (m_screenMode == Light) ? m_manager.color565(215, 218, 224) : m_manager.color565(45, 48, 56);

    // Draw 60x60 icons first so their opaque JPEG backgrounds never clip text
    for (int i = 0; i < days; i++) {
        const int x = (centre - columnSize) + i * columnSize;
        drawWeatherIcon(displayIndex, model.getDayIcon(i), x - 30, 36, 4);
    }

    // Subtle column dividers
    m_manager.drawLine(centre - columnSize / 2, 102, centre - columnSize / 2, 180, dividerColor);
    m_manager.drawLine(centre + columnSize / 2, 102, centre + columnSize / 2, 180, dividerColor);

    if (m_mode == MODE_PRECIP) {
        m_manager.drawString("3-DAY", centre, 24, 14, Align::MiddleCenter, mutedColor, m_backgroundColor);

        for (int i = 0; i < days; i++) {
            const int x = (centre - columnSize) + i * columnSize;

            String shortDayName = i18n(t_weekdays, weekday(m_time->getUnixEpoch() + (86400 * (i + 1))) - 1);
            shortDayName.remove(3);
            m_manager.drawString(shortDayName, x, 110, 18, Align::MiddleCenter, m_foregroundColor, m_backgroundColor);

            float pct = model.getDayPrecip(i);
            String pctStr = model.getDayPrecipStr(i);
            int pctFont = (pctStr.length() >= 4) ? 19 : 22;
            bool hasChance = (pct != NaN && pct > 0.0f);
            m_manager.drawString(pctStr, x, 144, pctFont, Align::MiddleCenter, hasChance ? rainColor : mutedColor, m_backgroundColor);

            // Mini precipitation probability bar
            const int barW = 44;
            const int barH = 6;
            const int barX = x - barW / 2;
            const int barY = 166;
            m_manager.fillRect(barX, barY, barW, barH, dividerColor);
            if (hasChance) {
                int fillW = static_cast<int>(roundf((pct / 100.0f) * barW));
                if (fillW < 2)
                    fillW = 2;
                if (fillW > barW)
                    fillW = barW;
                m_manager.fillRect(barX, barY, fillW, barH, rainColor);
            }
        }

        m_manager.drawString("PRECIP", centre, 204, 14, Align::MiddleCenter, rainColor, m_backgroundColor);
        m_manager.setFontColor(m_foregroundColor);
        m_manager.setBackgroundColor(m_backgroundColor);
        return;
    }

    if (m_mode == MODE_WIND) {
        static const char *const kCardinals[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        uint16_t windColor = (m_screenMode == Light) ? m_manager.color565(15, 140, 130) : m_manager.color565(70, 215, 195);
        m_manager.drawString("WIND", centre, 24, 14, Align::MiddleCenter, mutedColor, m_backgroundColor);

        for (int i = 0; i < days; i++) {
            const int x = (centre - columnSize) + i * columnSize;

            String shortDayName = i18n(t_weekdays, weekday(m_time->getUnixEpoch() + (86400 * (i + 1))) - 1);
            shortDayName.remove(3);
            m_manager.drawString(shortDayName, x, 110, 18, Align::MiddleCenter, m_foregroundColor, m_backgroundColor);

            float spd = model.getDayWindSpeed(i);
            float deg = model.getDayWindDeg(i);
            String spdStr = (spd != NaN) ? String(static_cast<int>(roundf(spd))) : String("--");
            int spdFont = (spdStr.length() >= 3) ? 19 : 22;
            m_manager.drawString(spdStr, x, 140, spdFont, Align::MiddleCenter, (spd != NaN) ? windColor : mutedColor, m_backgroundColor);

            if (deg != NaN) {
                while (deg < 0.0f)
                    deg += 360.0f;
                while (deg >= 360.0f)
                    deg -= 360.0f;
                int idx = static_cast<int>(floorf((deg + 22.5f) / 45.0f)) % 8;
                m_manager.drawString(kCardinals[idx], x, 168, 18, Align::MiddleCenter, mutedColor, m_backgroundColor);
            }
        }

        m_manager.drawString(m_weatherUnits == 0 ? "KM/H" : "MPH", centre, 204, 14, Align::MiddleCenter, windColor, m_backgroundColor);
        m_manager.setFontColor(m_foregroundColor);
        m_manager.setBackgroundColor(m_backgroundColor);
        return;
    }

    String highs[days];
    String lows[days];
    int highFontSize = 23;
    int lowFontSize = 20;
    for (int i = 0; i < days; i++) {
        highs[i] = model.getDayHigh(i, 0);
        lows[i] = model.getDayLow(i, 0);
        if (highs[i].length() > 4) {
            highFontSize = 19;
        }
        if (lows[i].length() > 4) {
            lowFontSize = 17;
        }
    }

    // Header
    m_manager.drawString("3-DAY", centre, 24, 14, Align::MiddleCenter, mutedColor, m_backgroundColor);

    for (int i = 0; i < days; i++) {
        const int x = (centre - columnSize) + i * columnSize;

        String shortDayName = i18n(t_weekdays, weekday(m_time->getUnixEpoch() + (86400 * (i + 1))) - 1);
        shortDayName.remove(3);
        m_manager.drawString(shortDayName, x, 110, 18, Align::MiddleCenter, m_foregroundColor, m_backgroundColor);
        m_manager.drawString(highs[i], x, 140, highFontSize, Align::MiddleCenter, highColor, m_backgroundColor);
        m_manager.drawString(lows[i], x, 168, lowFontSize, Align::MiddleCenter, lowColor, m_backgroundColor);
    }

    // Bottom color legend
    m_manager.drawString("HIGH", centre - 8, 204, 14, Align::MiddleRight, highColor, m_backgroundColor);
    m_manager.drawString("/", centre, 204, 14, Align::MiddleCenter, mutedColor, m_backgroundColor);
    m_manager.drawString("LOW", centre + 8, 204, 14, Align::MiddleLeft, lowColor, m_backgroundColor);

    m_manager.setFontColor(m_foregroundColor);
    m_manager.setBackgroundColor(m_backgroundColor);
}

int WeatherWidget::getClockStamp() {
    return m_time->getHour() * 60 + m_time->getMinute();
}

void WeatherWidget::configureColors() {
    m_foregroundColor = m_screenMode == Light ? TFT_BLACK : TFT_WHITE;
    m_backgroundColor = m_screenMode == Light ? TFT_WHITE : TFT_BLACK;

    // NOTE: In Light mode, we draw decorative black chunks and display the high and low on them in white.
    //       It does not make sense to have glaring white chunks in dark mode, so we don't draw them at all,
    //       and display the high and low in white too.
    m_invertedForegroundColor = m_screenMode == Light ? m_backgroundColor : m_foregroundColor;
    m_invertedBackgroundColor = m_screenMode == Light ? m_foregroundColor : m_backgroundColor;

    m_manager.setBackgroundColor(m_backgroundColor);
}

String WeatherWidget::getName() {
    return "Weather";
}
