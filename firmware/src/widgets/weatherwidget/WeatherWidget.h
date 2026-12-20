#ifndef WEATHERWIDGET_H
#define WEATHERWIDGET_H

#include "GlobalTime.h"
#include "WeatherDataModel.h"
#include "WeatherFeed.h"
#include "Widget.h"
#include "config_helper.h"
#include <TaskManager.h>

class WeatherWidget : public Widget {
public:
    WeatherWidget(ScreenManager &manager, ConfigManager &config);
    ~WeatherWidget() override;
    void setup() override;
    void update(bool force = false) override;
    void draw(bool force = false) override;
    bool isItTimeToDraw() override;
    bool isItTimeToUpdate() override;
    String getName() override;

private:
    void displayClock(int displayIndex);
    void changeMode();
    void displayClock(int displayIndex, uint32_t background, uint32_t textColor);
    void showJPG(int displayIndex, int x, int y, const byte jpgData[], int size, int scale);
    void drawWeatherIcon(int displayIndex, const String &condition, int x, int y, int scale);
    void singleWeatherDeg(int displayIndex);
    void weatherText(int displayIndex);
    void threeDayWeather(int displayIndex);
    void drawSunArc(int displayIndex);
    void drawTempRangeArc(int displayIndex);
    void drawWindCompass(int displayIndex, int cx, int cy);
    int getClockStamp();
    void configureColors();
    WeatherFeed *createWeatherFeed();

    GlobalTime *m_time;
    int8_t m_mode;
    int m_feedType = WEATHER_FEED;

#ifdef WEATHER_UNITS_METRIC
    int m_weatherUnits = 0;
#else
    int m_weatherUnits = 1;
#endif

#ifdef WEATHER_SCREEN_MODE
    int m_screenMode = WEATHER_SCREEN_MODE;
#else
    int m_screenMode = Dark;
#endif
    uint16_t m_foregroundColor;
    uint16_t m_backgroundColor;
    uint16_t m_invertedForegroundColor;
    uint16_t m_invertedBackgroundColor;

#ifndef WEATHER_UPDATE_DELAY
    #define WEATHER_UPDATE_DELAY TimeFrequency::TenMinutes
#endif

#ifndef WEATHER_DRAW_DELAY
    #define WEATHER_DRAW_DELAY TimeFrequency::ThirtySeconds
#endif

    const int centre = 120; // Centre location of the screen(240x240)

    int m_clockStamp = 0;

    WeatherDataModel model;
    WeatherFeed *weatherFeed;

    const int MODE_TEMPS = 0;
    const int MODE_PRECIP = 1;
    const int MODE_WIND = 2;
    uint8_t m_dirtyOrbs = 0;
    bool m_autoCycleForecast = true;
    int m_forecastCycleSec = 15;
    unsigned long m_lastModeCycleMs = 0;

    WidgetTimer &m_drawTimer;
    WidgetTimer &m_updateTimer;
    unsigned long m_lastUpdateAttemptMs = 0;
};
#endif // WEATHERWIDGET_H
