#include "GlobalResources.h"
#include "GlobalTime.h"
#include "LogBuffer.h"
#include "MainHelper.h"
#include "TaskManager.h"
#include "WidgetRegistry.h"
#include "wifiwidget/WifiWidget.h"
#include <ArduinoLog.h>

TFT_eSPI tft = TFT_eSPI();

GlobalTime *globalTime{nullptr};
WifiWidget *wifiWidget{nullptr};
ScreenManager *sm{nullptr};
ConfigManager *config{nullptr};
OrbsWiFiManager *wifiManager{nullptr};
WidgetSet *widgetSet{nullptr};

void setup() {
    // Initialize global resources
    initializeGlobalResources();

#ifdef SERIAL_INTERFACE_INIT_DELAY
    // Add a delay to allow the serial interface to initialize
    delay(SERIAL_INTERFACE_INIT_DELAY);
#endif

    Serial.begin(115200);

    // Clear the serial buffer of any garbage
    while (Serial.available() > 0) {
        Serial.read();
    }

#ifdef LOG_TIMESTAMP
    Log.setPrefix(MainHelper::printPrefix);
#endif
    Log.begin(LOG_LEVEL, &LogBuffer::getInstance());
    Log.noticeln("Starting up...");
    Log.noticeln("PCB Version: %s", PCB_VERSION);

    wifiManager = new OrbsWiFiManager();
    config = new ConfigManager(*wifiManager);
    sm = new ScreenManager(tft);
    widgetSet = new WidgetSet(sm);

    // Pass references to MainHelper
    MainHelper::init(wifiManager, config, sm, widgetSet);
    MainHelper::setupLittleFS();
    MainHelper::setupConfig();
    MainHelper::setupButtons();
    MainHelper::showWelcome();

    pinMode(BUSY_PIN, OUTPUT);
    Log.noticeln("Connecting to WiFi");
    wifiWidget = new WifiWidget(*sm, *config, *wifiManager);
    wifiWidget->setup();

    globalTime = GlobalTime::getInstance();
    registerWidgets(widgetSet, sm, config);
    MainHelper::setupStartupWidget();
    config->setupWebPortal();
    MainHelper::resetCycleTimer();
}

void loop() {
    MainHelper::watchdogReset();
    if (wifiWidget->isConnected() == false) {
        MainHelper::checkFactoryResetButton();
        wifiWidget->update();
        wifiWidget->draw();
        widgetSet->setClearScreensOnDrawCurrent(); // Clear screen after wifiWidget
        delay(100);
    } else {
        if (!widgetSet->initialUpdateDone()) {
            widgetSet->initializeAllWidgetsData();
            unsigned long minSplashMs = MainHelper::getBootDurationMs();
            if (minSplashMs > 0UL) {
                while (millis() - MainHelper::getWelcomeStartMs() < minSplashMs) {
                    MainHelper::watchdogReset();
                    globalTime->updateTime();
                    wifiManager->process();
                    TaskManager::getInstance()->processAwaitingTasks();
                    TaskManager::getInstance()->processTaskResponses();
                    if (digitalRead(BUTTON_LEFT_PIN) == Button::PRESSED_LEVEL ||
                        digitalRead(BUTTON_MIDDLE_PIN) == Button::PRESSED_LEVEL ||
                        digitalRead(BUTTON_RIGHT_PIN) == Button::PRESSED_LEVEL) {
                        break;
                    }
                    delay(15);
                }
            }
        }
        globalTime->updateTime();

        MainHelper::checkButtons();
        MainHelper::updateHud();
        MainHelper::updateRebootTelemetry();
        MainHelper::checkWiFiHealth();

        widgetSet->updateCurrent();
        if (globalTime->getUnixEpoch() > 0) {
            MainHelper::updateBrightnessByTime(globalTime->getHour24(), globalTime->getMinute());
        }
        if (!MainHelper::isHudActive() && !MainHelper::isDisplaySleeping()) {
            // Never overlap Core 1 TTF/JPEG draws with Core 0 mbedTLS handshakes (prevents C0:HTTP:GET + C1:DRAW OOM panics).
            // Non-blocking take keeps buttons and WebPortal responsive while Core 0 finishes HTTPS requests.
            if (!drawTlsMutex || xSemaphoreTakeRecursive(drawTlsMutex, 0) == pdTRUE) {
                MainHelper::setCrashBreadcrumb("DRAW");
                widgetSet->drawCurrent();
                if (drawTlsMutex) {
                    xSemaphoreGiveRecursive(drawTlsMutex);
                }
            }
            MainHelper::checkCycleWidgets();
        }
        MainHelper::setCrashBreadcrumb("WEB");
        wifiManager->process();
        MainHelper::setCrashBreadcrumb("TASK_Q");
        TaskManager::getInstance()->processAwaitingTasks();
        MainHelper::setCrashBreadcrumb("TASK_RESP");
        TaskManager::getInstance()->processTaskResponses();
        MainHelper::setCrashBreadcrumb("IDLE");
        vTaskDelay(1);
    }
#ifdef MEMORY_DEBUG_INTERVAL
    ShowMemoryUsage::printSerial();
#endif
    MainHelper::restartIfNecessary();
}
