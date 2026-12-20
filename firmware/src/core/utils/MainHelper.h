#ifndef MAINHELPER_H
#define MAINHELPER_H

#include "Button.h"
#include "ConfigManager.h"
#include "OrbsWiFiManager.h"
#include "ScreenManager.h"
#include "ShowMemoryUsage.h"
#include "TFT_eSPI.h"
#include "WidgetSet.h"
#include "git_info.h"
#include <Arduino.h>

#define VERSION "1.2beta"

// Set defaults if not set in config.h
#ifndef TFT_BRIGHTNESS
    #define TFT_BRIGHTNESS 255
#endif

#if defined(DIM_START_HOUR) && defined(DIM_END_HOUR) && defined(DIM_BRIGHTNESS)
    #define DIM_ENABLED true
#else
    #define DIM_ENABLED false
#endif

#ifndef DIM_START_HOUR
    #define DIM_START_HOUR 22
#endif

#ifndef DIM_END_HOUR
    #define DIM_END_HOUR 7
#endif

#ifndef DIM_BRIGHTNESS
    #define DIM_BRIGHTNESS 128
#endif

#ifndef DIM_SUN_SYNC
    #define DIM_SUN_SYNC 0 // 0 = Fixed Hours, 1 = Sunrise / Sunset
#endif

#ifndef DIM_SUN_OFFSET
    #define DIM_SUN_OFFSET 0 // Minutes offset applied to sunset (+offset) and sunrise (-offset)
#endif

#ifndef NIGHT_LATITUDE
    #define NIGHT_LATITUDE ""
#endif

#ifndef NIGHT_LONGITUDE
    #define NIGHT_LONGITUDE ""
#endif

#ifndef WIDGET_CYCLE_DELAY
    #define WIDGET_CYCLE_DELAY 0
#endif

#ifndef NTP_SERVER
    #define NTP_SERVER "pool.ntp.org"
#endif

#ifndef WDT_TIMEOUT
    #define WDT_TIMEOUT 60 // Timeout in seconds
#endif

class MainHelper {
public:
    static void init(WiFiManager *wm, ConfigManager *cm, ScreenManager *sm, WidgetSet *ws);
    static void IRAM_ATTR isrButtonChangeLeft();
    static void IRAM_ATTR isrButtonChangeMiddle();
    static void IRAM_ATTR isrButtonChangeRight();

    static void setupButtons();
    static void setupConfig();
    static void setupStartupWidget();
    static void setupLittleFS();
    static void showWelcome();
    static bool hasCustomSplash();
    static unsigned long getWelcomeStartMs();
    static unsigned long getBootDurationMs();

    static void buttonPressed(uint8_t buttonId, ButtonState state);
    static void checkButtons();
    static void clearButtons();
    static void checkFactoryResetButton();

    static void checkCycleWidgets();
    static void resetCycleTimer();
    static bool isWidgetLocked();
    static void setWidgetLock(bool locked, bool showOverlay = true);
    static void toggleWidgetLock(bool showOverlay = true);

    static bool isHudActive();
    static bool isDisplaySleeping();
    static void updateHud();

    static String getDeviceHostname();

    static void setupWebPortalEndpoints();
    static void handleEndpointButton();
    static void handleEndpointButtons();
    static void handleEndpointWidget();
    static void handleEndpointLock();
    static void handleEndpointBrightness();
    static void handleEndpointSleep();
    static void handleEndpointListFiles();
    static void handleEndpointUploadFile();
    static void handleEndpointDeleteFile();
    static void handleEndpointDownloadFile();
    static void handleEndpointFetchFilesFromURL();
    static void handleEndpointStatus();
    static void handleEndpointStatusJson();
    static void handleEndpointRebootsClear();
    static void handleEndpointBackup();
    static void handleEndpointBackupExport();
    static void handleEndpointBackupImport();
    static void handleEndpointProfilesList();
    static void handleEndpointProfilesSave();
    static void handleEndpointProfilesLoad();
    static void handleEndpointProfilesDelete();
    static void handleEndpointProfilesDownload();
    static void handleEndpointLogs();
    static void handleEndpointLogsRaw();
    static void handleEndpointLogsClear();
    static void handleEndpointLogsLevel();
    static void handleEndpointStockValidate();

    static void restartIfNecessary();

    static void watchdogInit();
    static void watchdogReset();

    static void updateBrightnessByTime(uint8_t hour24, uint8_t minute = 0);
    static void setSunTimes(time_t sunriseUtc, time_t sunsetUtc);
    static void updateRebootTelemetry();
    static void setCrashBreadcrumb(const char *op, uint8_t core = 1);
    static void checkWiFiHealth();

    static void printPrefix(Print *_logOutput, int logLevel);
    static void eraseNVSAndRestart();
};

#endif
