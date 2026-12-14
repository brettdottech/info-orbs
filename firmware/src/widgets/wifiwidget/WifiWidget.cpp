#include "WifiWidget.h"
#include "MainHelper.h"
#include "OrbsWiFiManager.h"
#include "OrbsWiFiManagerConfig.h"
#include "Utils.h"
#include <ArduinoLog.h>
#include <WiFi.h>
#include <esp_task_wdt.h>

const int lineHeight = 40;
const int statusScreenIndex = 3;
const int fontSize = 19;
const int messageDelay = 5000;
#ifndef WIFI_IP_DISPLAY_DELAY
    #define WIFI_IP_DISPLAY_DELAY 2000
#endif
const unsigned long ipDisplayDelay = WIFI_IP_DISPLAY_DELAY;
const unsigned long directConnectTimeout = 10000; // ms before falling back to WiFiManager portal

WifiWidget::WifiWidget(ScreenManager &manager, ConfigManager &config, WiFiManager &wifiManager) : Widget(manager, config), m_wifiManager(wifiManager) {}

WifiWidget::~WifiWidget() {}

void WifiWidget::setup() {
    m_manager.setFont(DEFAULT_FONT);
    m_manager.setFontColor(TFT_WHITE);
    if (!MainHelper::hasCustomSplash()) {
        m_manager.selectScreen(statusScreenIndex);
        m_manager.clearScreen();
        m_manager.drawCentreString("Connecting", ScreenCenterX, ScreenCenterY - lineHeight, fontSize);
    }

    // Hold right button when connecting to power to reset wifi settings
    // these are stored by the ESP WiFi library
    if (digitalRead(BUTTON_RIGHT_PIN) == Button::PRESSED_LEVEL) {
        m_wifiManager.resetSettings();
        m_manager.selectScreen(statusScreenIndex);
        m_manager.clearScreen();
        m_manager.drawCentreString("Wifi Settings reset", ScreenCenterX, ScreenCenterY + lineHeight, fontSize);
        delay(messageDelay);
    }

    WiFi.mode(WIFI_STA); // For WiFiManager explicitly set mode to station, ESP defaults to STA+AP
    WiFi.setSleep(false); // Disable modem sleep (USB-powered device) to avoid DTIM latency on HTTPS/NTP/portal
    WiFi.setAutoReconnect(true);

#if (defined WIFI_SSID && defined WIFI_PASS)
    // Preload credentials from config.h
    m_wifiManager.preloadWiFi(WIFI_SSID, WIFI_PASS);
#endif

    // Top nav bar links to Controls, Setup, Status, Logs, Backup, and Files;
    // keep Home focused on live device overview + WiFi / Restart / Log Out system actions.
    std::vector<const char *> wm_menu = {"custom", "wifi", "restart"};
    // Remove unwanted buttons from the Info page
    m_wifiManager.setShowInfoUpdate(false);
    m_wifiManager.setShowInfoErase(false);
    const char *customMenuHtml = "<div id='homeDash'></div>\n"
                                 "<div id='logoutWrap' style='display:none;margin-bottom:10px'><button type='button' class='D' onclick='portalLogout()'>Log Out</button></div>\n";
    m_wifiManager.setCustomMenuHTML(customMenuHtml);
    m_wifiManager.setCustomHeadElement(WEBPORTAL_WM_HEAD_STYLE);
    m_wifiManager.setWebServerCallback([]() { MainHelper::setupWebPortalEndpoints(); });
    m_wifiManager.setMenu(wm_menu);
    m_wifiManager.setClass("invert"); // Dark mode
    m_wifiManager.setShowStaticFields(true);

    // Set WiFiManager to non-blocking so status and info can be displayed
    m_wifiManager.setConfigPortalBlocking(false);

    // If credentials are already saved, time out the fallback AP portal after 3 minutes
    // so the device recovers automatically after a router reboot / power outage
    if (m_wifiManager.getWiFiIsSaved()) {
        m_wifiManager.setConfigPortalTimeout(180);
    }

    // Use a static SSID to be able to show a static QR Code
    m_apssid = "InfoOrbs";

    m_wifiManager.setCleanConnect(true);
    m_wifiManager.setConnectRetries(5);
    m_connectStartMillis = millis();
    m_lastDotMillis = m_connectStartMillis;

    // Use configured custom hostname (or fallback InfoOrbs-<last 6 MAC digits>)
    String hostname = MainHelper::getDeviceHostname();
    WiFi.setHostname(hostname.c_str());
    m_wifiManager.setHostname(hostname);

    Log.noticeln("Hostname: %s", hostname.c_str());

    // Connect directly at full TX power when saved credentials exist, avoiding
    // WiFiManager::autoConnect()'s WIFI_OFF teardown and 0x3007 reconnect race.
    bool preConnected = false;
    String savedSsid = m_wifiManager.getWiFiSSID();
    String savedPass = m_wifiManager.getWiFiPass();
    if (savedSsid.length() > 0) {
        preConnected = tryDirectConnect(savedSsid, savedPass);
        Log.infoln("Direct WiFi connect %s.", preConnected ? "succeeded" : "did not succeed, falling back to WiFiManager");
    }

    // Skip autoConnect() when pre-connect already succeeded: WiFiManager::autoConnect()
    // calls WiFi.mode(WIFI_OFF) whenever a hostname is set, which tears down the live
    // connection, resets TX power, and races with ESP-IDF auto-reconnect (0x3007).
    if (preConnected || m_wifiManager.autoConnect(m_apssid.c_str())) {
        Log.infoln("WifiManager connected.");
    } else { // ...if connection fails (no saved credentials), it starts an access point with a WiFi setup portal at 192.168.4.1
        m_configPortalRunning = true;
        Log.infoln("Configuration portal running.");
        m_manager.selectScreen(statusScreenIndex);
        m_manager.clearScreen();
        m_manager.drawCentreString("Configure", ScreenCenterX, ScreenCenterY - lineHeight, fontSize);
        m_manager.selectScreen(statusScreenIndex + 1);
        m_manager.drawCentreString("Connect", ScreenCenterX, ScreenCenterY - lineHeight * 2, fontSize);
        m_manager.drawCentreString("phone or PC", ScreenCenterX, ScreenCenterY - lineHeight, fontSize);
        m_manager.drawCentreString("to WiFi network:", ScreenCenterX, ScreenCenterY, fontSize);
        m_manager.setFontColor(TFT_SKYBLUE);
        m_manager.drawCentreString(m_apssid, ScreenCenterX, ScreenCenterY + lineHeight, fontSize);
        m_manager.setFontColor(TFT_GREENYELLOW);
        m_manager.drawCentreString("192.168.4.1", ScreenCenterX, ScreenCenterY + lineHeight * 2, fontSize);
    }
}

void WifiWidget::update(bool force) {
    // If WiFiManager is non-blocking, this keeps the configuration portal running
    m_wifiManager.process();

    if (WiFi.status() == WL_CONNECTED) {
        if (!m_isConnected) {
            WiFi.setSleep(false); // Re-apply after WiFiManager/AP fallback transitions
            m_isConnected = true;
            m_configPortalRunning = false;
            m_connectionFailed = false;
            m_connectionString = "Connected";
            m_ipaddress = WiFi.localIP().toString();
            Log.infoln("IP address: %s", m_ipaddress.c_str());
            // Start the WebPortal
            m_wifiManager.startWebPortal();
        }
    } else {
        unsigned long now = millis();
        if (now - m_lastDotMillis >= 500UL) {
            m_lastDotMillis = now;
            m_dotsString += " . ";
            Serial.print(".");
            if (m_dotsString.length() > 9) {
                m_dotsString = "";
            }
        }
        // If a saved-credential config portal timed out, retry connecting to saved WiFi
        if (m_configPortalRunning && !m_wifiManager.getConfigPortalActive()) {
            Log.infoln("Config portal timed out; retrying saved WiFi connection...");
            m_configPortalRunning = false;
            m_connectStartMillis = now;
            WiFi.reconnect();
        }
        if (!m_configPortalRunning && (now - m_connectStartMillis > m_connectionTimeout)) {
            if (!m_connectionFailed) {
                m_connectionFailed = true;
                connectionTimedOut();
            } else if (m_hasDisplayedError) {
                // Retry WiFi connection after showing timeout error instead of stalling forever
                m_connectionFailed = false;
                m_hasDisplayedError = false;
                m_connectStartMillis = now;
                WiFi.reconnect();
            }
        }
    }
}

void WifiWidget::draw(bool force) {
    m_manager.selectScreen(statusScreenIndex);
    const int blankRectTop = ScreenCenterY + lineHeight / 2;

    if (!m_isConnected && !m_connectionFailed) {
        if (!MainHelper::hasCustomSplash()) {
            m_manager.fillRect(0, blankRectTop, ScreenWidth, ScreenHeight - blankRectTop, TFT_BLACK);
            m_manager.drawCentreString(m_dotsString, ScreenCenterX, ScreenCenterY + lineHeight, fontSize);
        }
    } else if (m_isConnected && !m_hasDisplayedSuccess) {
        m_hasDisplayedSuccess = true;
        Log.infoln("Connected to WiFi");
        if (MainHelper::hasCustomSplash()) {
            // Keep the full 5-orb custom splash unobstructed while WidgetSet initializes;
            // minimum display time is enforced in main.cpp right before the startup widget draws.
            return;
        }
        m_manager.clearScreen();
        m_manager.drawCentreString("Success", ScreenCenterX, ScreenCenterY, fontSize);
        m_manager.selectScreen(statusScreenIndex + 1);
        m_manager.clearScreen();
        m_manager.drawCentreString("IP Address", ScreenCenterX, ScreenCenterY - lineHeight, fontSize);
        m_manager.drawCentreString(m_ipaddress, ScreenCenterX, ScreenCenterY + lineHeight, fontSize);
        // Keep the freshly started WebPortal responsive while briefly showing the IP screen;
        // any button press skips the remaining wait immediately.
        unsigned long start = millis();
        bool skipped = false;
        while (millis() - start < ipDisplayDelay) {
            esp_task_wdt_reset();
            m_wifiManager.process();
            if (digitalRead(BUTTON_LEFT_PIN) == Button::PRESSED_LEVEL ||
                digitalRead(BUTTON_MIDDLE_PIN) == Button::PRESSED_LEVEL ||
                digitalRead(BUTTON_RIGHT_PIN) == Button::PRESSED_LEVEL) {
                skipped = true;
                break;
            }
            delay(25);
        }
        if (skipped) {
            unsigned long releaseStart = millis();
            while ((digitalRead(BUTTON_LEFT_PIN) == Button::PRESSED_LEVEL ||
                    digitalRead(BUTTON_MIDDLE_PIN) == Button::PRESSED_LEVEL ||
                    digitalRead(BUTTON_RIGHT_PIN) == Button::PRESSED_LEVEL) &&
                   millis() - releaseStart < 1000UL) {
                delay(20);
            }
            MainHelper::clearButtons();
        }
    } else if (m_connectionFailed && !m_hasDisplayedError) {
        m_hasDisplayedError = true;
        m_manager.fillRect(0, blankRectTop, ScreenWidth, ScreenHeight - blankRectTop, TFT_BLACK);
        m_manager.drawCentreString(m_connectionString, ScreenCenterX, ScreenCenterY + lineHeight, fontSize);
        delay(messageDelay);
    }
}

void WifiWidget::buttonPressed(uint8_t buttonId, ButtonState state) {
}

void WifiWidget::connectionTimedOut() {
    switch (WiFi.status()) {
    case WL_CONNECTED:
        m_connectionString = "Connected";
        break;
    case WL_NO_SSID_AVAIL:
        m_connectionString = "No SSID available";
        break;
    case WL_CONNECT_FAILED:
        m_connectionString = "Connection failed";
        break;
    case WL_IDLE_STATUS:
        m_connectionString = "Idle status";
        break;
    case WL_DISCONNECTED:
        m_connectionString = "Disconnected";
        break;
    default:
        m_connectionString = "Unknown";
        break;
    }
}

bool WifiWidget::tryDirectConnect(const String &ssid, const String &pass) {
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    WiFi.begin(ssid.c_str(), pass.c_str());

    unsigned long attemptStart = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - attemptStart < directConnectTimeout) {
        esp_task_wdt_reset();
        delay(100);
    }

    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }
    WiFi.disconnect(false);
    return false;
}

String WifiWidget::getName() {
    return "WiFi";
}
