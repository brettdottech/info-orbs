#include "MQTTWidget.h"
#include "MQTTTranslations.h"
#include "TaskFactory.h"
#include <ArduinoLog.h>
#include <LittleFS.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>

namespace {
    constexpr unsigned long SETUP_DRAW_GRACE_MS = 150;
    constexpr unsigned long AUTO_HISTORY_INTERVAL_MS = 60000UL;
    constexpr size_t MAX_GRAPH_POINTS = 40;
    constexpr size_t MAX_AUTO_HISTORY_SERIES = 16;

    constexpr int ARC_OUTER_R = 119;
    constexpr int ARC_INNER_R = 110;
    constexpr int ARC_CLEAR_INNER_R = 106;
    constexpr int ARC_SAFE_CLEAR_R = 106;
    constexpr uint16_t DEFAULT_ARC_BG = 0x2945; // subtle dark grey track

    // Vector icon zone (centered at top of orb, well inside ARC_SAFE_CLEAR_R)
    constexpr int ICON_CX = 120;
    constexpr int ICON_CY = 34;
    constexpr int ICON_CLEAR_TOP = 17;
    constexpr int ICON_CLEAR_BOTTOM = 51;

    // Page indicator dots strip (centered near bottom, inside ARC_INNER_R)
    constexpr int DOTS_CY = 222;
    constexpr int DOTS_CLEAR_TOP = 216;
    constexpr int DOTS_CLEAR_BOTTOM = 229;

    // Lower-orb graph bounding box (comfortably inside ARC_INNER_R = 110)
    constexpr int GRAPH_X = 52;
    constexpr int GRAPH_W = 136;
    constexpr int GRAPH_Y = 154;
    constexpr int GRAPH_H = 40;
    constexpr int GRAPH_PAD = 4;

    bool computeLineClearBand(int targetY, int targetSize, int other1Y, int other1Size, bool other1Present, int other2Y, int other2Size, bool other2Present, int &clearTop, int &clearBottom) {
        int halfH = (targetSize * 85) / 100 + 6;
        clearTop = max(0, targetY - halfH);
        clearBottom = min(ScreenHeight, targetY + halfH);

        auto clampAgainst = [&](int otherY, int otherSize, bool present) -> bool {
            if (!present) {
                return true;
            }
            int totalSize = max(1, otherSize + targetSize);
            if (otherY < targetY) {
                int split = otherY + ((targetY - otherY) * otherSize) / totalSize;
                if (split >= targetY - (targetSize * 55) / 100) {
                    return false;
                }
                clearTop = max(clearTop, split);
            } else if (otherY > targetY) {
                int split = targetY + ((otherY - targetY) * targetSize) / totalSize;
                if (split <= targetY + (targetSize * 55) / 100) {
                    return false;
                }
                clearBottom = min(clearBottom, split);
            } else {
                return false;
            }
            return true;
        };

        if (!clampAgainst(other1Y, other1Size, other1Present)) {
            return false;
        }
        if (!clampAgainst(other2Y, other2Size, other2Present)) {
            return false;
        }
        return clearBottom > clearTop;
    }

    void clearBandArea(ScreenManager &manager, int yTop, int yBottom, bool avoidArc, uint16_t bgColor) {
        if (yBottom <= yTop) {
            return;
        }
        if (!avoidArc) {
            manager.fillRect(0, yTop, ScreenWidth, yBottom - yTop, bgColor);
            return;
        }
        // Clear row-by-row to the exact circular chord inside ARC_SAFE_CLEAR_R so wide strings leave no edge artifacts
        for (int y = yTop; y < yBottom; y++) {
            int dy = abs(y - ScreenCenterY);
            if (dy >= ARC_SAFE_CLEAR_R) {
                continue;
            }
            int dx = static_cast<int>(sqrtf(static_cast<float>(ARC_SAFE_CLEAR_R * ARC_SAFE_CLEAR_R - dy * dy)));
            if (dx > 0) {
                manager.fillRect(ScreenCenterX - dx, y, dx * 2, 1, bgColor);
            }
        }
    }

    bool parseLeadingFloat(const String &str, float &outVal) {
        String cleaned;
        cleaned.reserve(str.length());
        for (unsigned int i = 0; i < str.length(); i++) {
            char c = str.charAt(i);
            if (c != ',') {
                cleaned += c;
            }
        }
        const char *start = cleaned.c_str();
        char *endPtr = nullptr;
        float v = strtof(start, &endPtr);
        if (endPtr == start || isnan(v) || isinf(v)) {
            return false;
        }
        outVal = v;
        return true;
    }

    bool floatVectorsEqual(const std::vector<float> &a, const std::vector<float> &b) {
        if (a.size() != b.size()) {
            return false;
        }
        for (size_t i = 0; i < a.size(); i++) {
            if (fabsf(a[i] - b[i]) > 0.0005f) {
                return false;
            }
        }
        return true;
    }
} // namespace

bool OrbDialConfig::equals(const OrbDialConfig &other) const {
    if (enabled != other.enabled) {
        return false;
    }
    if (!enabled) {
        return true;
    }
    return fabsf(minVal - other.minVal) < 0.01f &&
           fabsf(maxVal - other.maxVal) < 0.01f &&
           fabsf(loVal - other.loVal) < 0.01f &&
           fabsf(hiVal - other.hiVal) < 0.01f &&
           fabsf(val - other.val) < 0.05f &&
           colLo == other.colLo &&
           colOk == other.colOk &&
           colHi == other.colHi;
}

// Initialize the static instance pointer
MQTTWidget *MQTTWidget::instance = nullptr;

// Static callback proxy to forward MQTT messages to the class instance
void MQTTWidget::staticCallback(char *topic, byte *payload, unsigned int length) {
    if (instance) {
        instance->callback(topic, payload, length);
    }
}

// Constructor
MQTTWidget::MQTTWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config),
      m_drawTimer(addDrawRefreshFrequency(MQTT_DRAW_DELAY)),
      m_updateTimer(addUpdateRefreshFrequency(MQTT_UPDATE_DELAY)),
      mqttClient(wifiClient) {

    // Assign the current instance to the static pointer
    instance = this;

// Set defaults from config.h
#ifdef MQTT_WIDGET_HOST
    mqttHost = MQTT_WIDGET_HOST;
#endif
#ifdef MQTT_WIDGET_PORT
    mqttPort = MQTT_WIDGET_PORT;
#endif
#ifdef MQTT_SETUP_TOPIC
    mqttSetupTopic = MQTT_SETUP_TOPIC;
#endif
#ifdef MQTT_WIDGET_USER
    mqttUser = MQTT_WIDGET_USER;
#endif
#ifdef MQTT_WIDGET_PASS
    mqttPass = MQTT_WIDGET_PASS;
#endif
    m_enabled = (INCLUDE_MQTT == WIDGET_ON);
    m_config.addConfigBool("MqttWidget", "mqttEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigString("MqttWidget", "mqttHost", &mqttHost, 30, t_mqttHost, false);
    m_config.addConfigInt("MqttWidget", "mqttPort", &mqttPort, t_mqttPort, false);
    m_config.addConfigString("MqttWidget", "mqttSetupTopic", &mqttSetupTopic, 100, t_mqttSetupTopic, false);
    m_config.addConfigString("MqttWidget", "mqttUser", &mqttUser, 20, t_mqttUser, false);
    m_config.addConfigString("MqttWidget", "mqttPass", &mqttPass, 50, t_mqttPass, false);

    // Set MQTT broker server, socket timeouts, keep-alive, and packet buffer size
    wifiClient.setTimeout(3);
    mqttClient.setServer(mqttHost.c_str(), mqttPort);
    mqttClient.setKeepAlive(60); // Prevent broker disconnects while viewing other widgets
    mqttClient.setSocketTimeout(3); // Never block loop() for 10s on a stalled broker socket
    mqttClient.setBufferSize(4096);

    // Set the static callback proxy
    mqttClient.setCallback(staticCallback);
}

MQTTWidget::~MQTTWidget() {
    for (auto &orb : orbConfigs) {
        if (orb.imgGen) {
            orb.imgGen->fetch_add(1);
        }
    }
    if (instance == this) {
        instance = nullptr;
    }
}

// Helper function to map color strings (TFT_* names or #RRGGBB hex) to uint16_t RGB565
uint16_t MQTTWidget::getColorFromString(const String &colorStr) {
    if (colorStr.length() == 7 && colorStr.charAt(0) == '#') {
        bool validHex = true;
        for (int i = 1; i < 7; i++) {
            if (!isxdigit(static_cast<unsigned char>(colorStr.charAt(i)))) {
                validHex = false;
                break;
            }
        }
        if (validHex) {
            unsigned long rgb = strtoul(colorStr.c_str() + 1, nullptr, 16);
            uint8_t r = static_cast<uint8_t>((rgb >> 16) & 0xFF);
            uint8_t g = static_cast<uint8_t>((rgb >> 8) & 0xFF);
            uint8_t b = static_cast<uint8_t>(rgb & 0xFF);
            return m_manager.color565(r, g, b);
        }
    }

    if (colorStr.equalsIgnoreCase("TFT_BLACK")) {
        return TFT_BLACK;
    } else if (colorStr.equalsIgnoreCase("TFT_NAVY")) {
        return TFT_NAVY;
    } else if (colorStr.equalsIgnoreCase("TFT_DARKGREEN")) {
        return TFT_DARKGREEN;
    } else if (colorStr.equalsIgnoreCase("TFT_DARKCYAN")) {
        return TFT_DARKCYAN;
    } else if (colorStr.equalsIgnoreCase("TFT_MAROON")) {
        return TFT_MAROON;
    } else if (colorStr.equalsIgnoreCase("TFT_PURPLE")) {
        return TFT_PURPLE;
    } else if (colorStr.equalsIgnoreCase("TFT_OLIVE")) {
        return TFT_OLIVE;
    } else if (colorStr.equalsIgnoreCase("TFT_LIGHTGREY")) {
        return TFT_LIGHTGREY;
    } else if (colorStr.equalsIgnoreCase("TFT_DARKGREY")) {
        return TFT_DARKGREY;
    } else if (colorStr.equalsIgnoreCase("TFT_BLUE")) {
        return TFT_BLUE;
    } else if (colorStr.equalsIgnoreCase("TFT_GREEN")) {
        return TFT_GREEN;
    } else if (colorStr.equalsIgnoreCase("TFT_CYAN")) {
        return TFT_CYAN;
    } else if (colorStr.equalsIgnoreCase("TFT_RED")) {
        return TFT_RED;
    } else if (colorStr.equalsIgnoreCase("TFT_MAGENTA")) {
        return TFT_MAGENTA;
    } else if (colorStr.equalsIgnoreCase("TFT_YELLOW")) {
        return TFT_YELLOW;
    } else if (colorStr.equalsIgnoreCase("TFT_WHITE")) {
        return TFT_WHITE;
    } else if (colorStr.equalsIgnoreCase("TFT_ORANGE")) {
        return TFT_ORANGE;
    } else if (colorStr.equalsIgnoreCase("TFT_GREENYELLOW")) {
        return TFT_GREENYELLOW;
    } else if (colorStr.equalsIgnoreCase("TFT_PINK")) {
        return TFT_PINK;
    } else if (colorStr.equalsIgnoreCase("TFT_BROWN")) {
        return TFT_BROWN;
    } else if (colorStr.equalsIgnoreCase("TFT_GOLD")) {
        return TFT_GOLD;
    } else if (colorStr.equalsIgnoreCase("TFT_SILVER")) {
        return TFT_SILVER;
    } else if (colorStr.equalsIgnoreCase("TFT_SKYBLUE")) {
        return TFT_SKYBLUE;
    } else if (colorStr.equalsIgnoreCase("TFT_VIOLET")) {
        return TFT_VIOLET;
    }

    return TFT_BLACK; // Default color if unknown
}

OrbGraphType MQTTWidget::getGraphTypeFromString(const String &graphStr) const {
    if (graphStr.equalsIgnoreCase("line") || graphStr.equalsIgnoreCase("sparkline")) {
        return OrbGraphType::Line;
    } else if (graphStr.equalsIgnoreCase("bar") || graphStr.equalsIgnoreCase("bars")) {
        return OrbGraphType::Bar;
    }
    return OrbGraphType::None;
}

OrbIconType MQTTWidget::getIconTypeFromString(const String &iconStr) const {
    if (iconStr.equalsIgnoreCase("garage")) {
        return OrbIconType::Garage;
    } else if (iconStr.equalsIgnoreCase("garage_open")) {
        return OrbIconType::GarageOpen;
    } else if (iconStr.equalsIgnoreCase("flame") || iconStr.equalsIgnoreCase("grill") || iconStr.equalsIgnoreCase("fire")) {
        return OrbIconType::Flame;
    } else if (iconStr.equalsIgnoreCase("printer") || iconStr.equalsIgnoreCase("nozzle") || iconStr.equalsIgnoreCase("3d")) {
        return OrbIconType::Printer;
    } else if (iconStr.equalsIgnoreCase("temp") || iconStr.equalsIgnoreCase("thermometer")) {
        return OrbIconType::Temp;
    } else if (iconStr.equalsIgnoreCase("drop") || iconStr.equalsIgnoreCase("humidity") || iconStr.equalsIgnoreCase("water")) {
        return OrbIconType::Drop;
    } else if (iconStr.equalsIgnoreCase("air") || iconStr.equalsIgnoreCase("co2") || iconStr.equalsIgnoreCase("wind")) {
        return OrbIconType::Air;
    } else if (iconStr.equalsIgnoreCase("shield") || iconStr.equalsIgnoreCase("pihole")) {
        return OrbIconType::Shield;
    } else if (iconStr.equalsIgnoreCase("sun") || iconStr.equalsIgnoreCase("sunrise") || iconStr.equalsIgnoreCase("sunset")) {
        return OrbIconType::Sun;
    } else if (iconStr.equalsIgnoreCase("moon") || iconStr.equalsIgnoreCase("night")) {
        return OrbIconType::Moon;
    } else if (iconStr.equalsIgnoreCase("tv") || iconStr.equalsIgnoreCase("media")) {
        return OrbIconType::Tv;
    } else if (iconStr.equalsIgnoreCase("server") || iconStr.equalsIgnoreCase("nas")) {
        return OrbIconType::Server;
    } else if (iconStr.equalsIgnoreCase("battery") || iconStr.equalsIgnoreCase("batt")) {
        return OrbIconType::Battery;
    } else if (iconStr.equalsIgnoreCase("lock") || iconStr.equalsIgnoreCase("locked")) {
        return OrbIconType::Lock;
    } else if (iconStr.equalsIgnoreCase("unlock") || iconStr.equalsIgnoreCase("unlocked")) {
        return OrbIconType::Unlock;
    } else if (iconStr.equalsIgnoreCase("alert") || iconStr.equalsIgnoreCase("warning")) {
        return OrbIconType::Alert;
    }
    return OrbIconType::None;
}

TTF_Font MQTTWidget::getFontFromString(const String &fontStr) const {
    if (fontStr.equalsIgnoreCase("dseg7")) {
        return TTF_Font::DSEG7;
    } else if (fontStr.equalsIgnoreCase("dseg14")) {
        return TTF_Font::DSEG14;
    } else if (fontStr.equalsIgnoreCase("frontier") || fontStr.equalsIgnoreCase("final_frontier")) {
        return TTF_Font::FINAL_FRONTIER;
    }
    return DEFAULT_FONT;
}

uint8_t MQTTWidget::sanitizeJpgScale(int rawScale) const {
    if (rawScale == 2 || rawScale == 4 || rawScale == 8) {
        return static_cast<uint8_t>(rawScale);
    }
    return 1;
}

void MQTTWidget::queueImageFetch(OrbConfig &orb) {
    if (orb.imgUrl.isEmpty() || orb.imgFetchInFlight || orb.orbid < 0 || orb.orbid >= NUM_SCREENS) {
        return;
    }
    TaskManager *tm = TaskManager::getInstance();
    if (!tm) {
        return;
    }

    int targetOrbId = orb.orbid;
    String url = orb.imgUrl;
    if (!orb.imgGen) {
        orb.imgGen = std::make_shared<std::atomic<uint32_t>>(0);
    }
    uint32_t reqGen = orb.imgGen->load();
    orb.imgFetchInFlight = true;
    orb.lastImgFetchMs = millis();

    MQTTWidget *self = this;
    auto task = TaskFactory::createHttpBinaryGetTask(
        url,
        [self, targetOrbId, url, reqGen](int httpCode, std::shared_ptr<std::vector<uint8_t>> data) {
            if (MQTTWidget::instance != self) {
                return;
            }
            for (auto &o : self->orbConfigs) {
                if (o.orbid != targetOrbId) {
                    continue;
                }
                if (o.imgGen && o.imgGen->load() != reqGen) {
                    break;
                }
                o.imgFetchInFlight = false;
                if (httpCode == 200 && data && !data->empty() && o.imgUrl.equals(url)) {
                    o.imgData = std::move(data);
                    o.imgRevision++;
                    o.dirty = true;
                    if (self->m_everDrawn) {
                        self->requestDraw();
                    }
                } else if (httpCode != 200 && httpCode != -105) {
                    Log.warningln("MQTT orb %d image fetch failed (code=%d)", targetOrbId, httpCode);
                }
                break;
            }
        },
        orb.imgAuth,
        49152,
        orb.imgGen,
        reqGen);
    if (!tm->addTask(std::move(task))) {
        orb.imgFetchInFlight = false;
    }
}

bool MQTTWidget::applyDialJson(OrbConfig &orb, JsonVariant dialVariant) {
    if (dialVariant.is<JsonObject>()) {
        JsonObject d = dialVariant.as<JsonObject>();
        OrbDialConfig next = orb.dial;
        next.enabled = true;
        if (d["min"].is<float>() || d["min"].is<int>()) {
            next.minVal = d["min"].as<float>();
        }
        if (d["max"].is<float>() || d["max"].is<int>()) {
            next.maxVal = d["max"].as<float>();
        }
        if (d["lo"].is<float>() || d["lo"].is<int>()) {
            next.loVal = d["lo"].as<float>();
        }
        if (d["hi"].is<float>() || d["hi"].is<int>()) {
            next.hiVal = d["hi"].as<float>();
        }
        if (d["val"].is<float>() || d["val"].is<int>()) {
            next.val = d["val"].as<float>();
        } else {
            float parsed = 0.0f;
            if (parseLeadingFloat(orb.currentValue, parsed)) {
                next.val = parsed;
            }
        }
        if (d["col_lo"].is<const char *>()) {
            next.colLo = getColorFromString(d["col_lo"].as<String>());
        }
        if (d["col_ok"].is<const char *>()) {
            next.colOk = getColorFromString(d["col_ok"].as<String>());
        }
        if (d["col_hi"].is<const char *>()) {
            next.colHi = getColorFromString(d["col_hi"].as<String>());
        }
        if (!orb.dial.equals(next)) {
            orb.dial = next;
            return true;
        }
        return false;
    } else if (dialVariant.is<bool>() || dialVariant.is<const char *>()) {
        bool disable = (dialVariant.is<bool>() && !dialVariant.as<bool>()) || dialVariant.is<const char *>();
        if (disable && orb.dial.enabled) {
            orb.dial.enabled = false;
            return true;
        }
    }
    return false;
}

String MQTTWidget::variantToString(JsonVariant value) const {
    if (value.is<bool>()) {
        return value.as<bool>() ? String("true") : String("false");
    } else if (value.is<long>() || value.is<int>()) {
        return String(value.as<long>());
    } else if (value.is<float>() || value.is<double>()) {
        return String(value.as<float>(), 3); // 3 decimal places
    } else if (value.is<const char *>()) {
        return String(value.as<const char *>());
    }
    return value.as<String>();
}

void MQTTWidget::recordAutoHistory(OrbConfig &orb) {
    if (orb.graphType == OrbGraphType::None || orb.hasExplicitPoints || !orb.hasValue) {
        return;
    }
    float numericVal = 0.0f;
    if (!parseLeadingFloat(orb.currentValue, numericVal)) {
        return;
    }

    String key = !orb.orbdesc.isEmpty() ? orb.orbdesc : (String("orb") + String(orb.orbid));
    auto it = m_autoHistory.find(key);
    if (it == m_autoHistory.end()) {
        if (m_autoHistory.size() >= MAX_AUTO_HISTORY_SERIES) {
            auto oldest = m_autoHistory.begin();
            for (auto scan = m_autoHistory.begin(); scan != m_autoHistory.end(); ++scan) {
                if (scan->second.lastSampleMs < oldest->second.lastSampleMs) {
                    oldest = scan;
                }
            }
            m_autoHistory.erase(oldest);
        }
        it = m_autoHistory.emplace(key, AutoHistorySeries{}).first;
    }

    AutoHistorySeries &series = it->second;
    unsigned long now = millis();
    bool valueChanged = series.points.empty() || fabsf(series.points.back() - numericVal) > 0.001f;
    bool intervalElapsed = !series.points.empty() && (now - series.lastSampleMs) >= AUTO_HISTORY_INTERVAL_MS;

    if (valueChanged || intervalElapsed) {
        if (series.points.size() >= MAX_GRAPH_POINTS) {
            series.points.erase(series.points.begin());
        }
        series.points.push_back(numericVal);
        series.lastSampleMs = now;
    }
}

const std::vector<float> &MQTTWidget::getEffectiveGraphPoints(const OrbConfig &orb) const {
    static const std::vector<float> emptyPoints;
    if (orb.graphType == OrbGraphType::None) {
        return emptyPoints;
    }
    if (orb.hasExplicitPoints) {
        return orb.graphPoints;
    }
    String key = !orb.orbdesc.isEmpty() ? orb.orbdesc : (String("orb") + String(orb.orbid));
    auto it = m_autoHistory.find(key);
    if (it != m_autoHistory.end()) {
        return it->second.points;
    }
    return emptyPoints;
}

void MQTTWidget::clearRimRing(uint16_t bgColor) {
    m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, 120, ARC_CLEAR_INNER_R, 0, 360, bgColor, bgColor, false);
}

void MQTTWidget::drawArcOverlay(const OrbConfig &orb, int arcSweep) {
    uint16_t fg = orb.hasCustomArcColor ? orb.arcColor : orb.orbTextColor;
    uint16_t track = orb.arcBgColor;

    if (arcSweep < 0) {
        clearRimRing(orb.orbBgColor);
        return;
    }
    if (arcSweep == 0) {
        m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, 0, 360, track, orb.orbBgColor, false);
        return;
    }
    if (arcSweep >= 360) {
        m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, 0, 360, fg, orb.orbBgColor, false);
        return;
    }

    int startA = 180; // 12 o'clock in TFT_eSPI (0° is 6 o'clock, clockwise)
    int endA = (startA + arcSweep) % 360;
    m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, endA, startA, track, orb.orbBgColor, false);
    m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, startA, endA, fg, orb.orbBgColor, true);
}

void MQTTWidget::drawDialOverlay(const OrbConfig &orb) {
    const OrbDialConfig &d = orb.dial;
    if (!d.enabled) {
        clearRimRing(orb.orbBgColor);
        return;
    }

    // Clear the full rim first so any previous 360° arc or old indicator dot is wiped cleanly
    clearRimRing(orb.orbBgColor);

    float span = d.maxVal - d.minVal;
    if (span < 0.01f) {
        span = 1.0f;
    }

    // 270° horseshoe from 45° (7:30) clockwise around top (180°) to 315° (4:30)
    constexpr float START_DEG = 45.0f;
    constexpr float SWEEP_DEG = 270.0f;
    auto valToDeg = [&](float v) -> int {
        float norm = constrain((v - d.minVal) / span, 0.0f, 1.0f);
        return static_cast<int>(roundf(START_DEG + norm * SWEEP_DEG));
    };

    int aMin = 45;
    int aLo = valToDeg(d.loVal);
    int aHi = valToDeg(d.hiVal);
    int aMax = 315;
    if (aLo > aHi) {
        int tmp = aLo;
        aLo = aHi;
        aHi = tmp;
    }

    if (aLo > aMin) {
        m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, aMin, aLo, d.colLo, orb.orbBgColor, true);
    }
    if (aHi > aLo) {
        m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, aLo, aHi, d.colOk, orb.orbBgColor, (aLo == aMin || aHi == aMax));
    }
    if (aMax > aHi) {
        m_manager.drawSmoothArc(ScreenCenterX, ScreenCenterY, ARC_OUTER_R, ARC_INNER_R, aHi, aMax, d.colHi, orb.orbBgColor, true);
    }

    // Draw bright indicator dot on the rim at d.val
    float normVal = constrain((d.val - d.minVal) / span, 0.0f, 1.0f);
    float rad = (START_DEG + normVal * SWEEP_DEG) * (PI / 180.0f);
    float midR = 114.5f;
    int mx = ScreenCenterX - static_cast<int>(roundf(midR * sinf(rad)));
    int my = ScreenCenterY + static_cast<int>(roundf(midR * cosf(rad)));
    m_manager.fillCircle(mx, my, 6, TFT_BLACK);
    m_manager.fillCircle(mx, my, 4, TFT_WHITE);
}

void MQTTWidget::drawIconOverlay(const OrbConfig &orb) {
    m_manager.fillRect(ICON_CX - 18, ICON_CLEAR_TOP, 36, ICON_CLEAR_BOTTOM - ICON_CLEAR_TOP, orb.orbBgColor);
    if (orb.iconType == OrbIconType::None) {
        return;
    }

    uint16_t col = orb.hasCustomIconColor ? orb.iconColor : orb.orbTextColor;
    int cx = ICON_CX;
    int cy = ICON_CY;

    switch (orb.iconType) {
    case OrbIconType::Garage:
        m_manager.drawLine(cx - 13, cy - 2, cx, cy - 12, col);
        m_manager.drawLine(cx, cy - 12, cx + 13, cy - 2, col);
        m_manager.drawLine(cx - 13, cy - 1, cx, cy - 11, col);
        m_manager.drawLine(cx, cy - 11, cx + 13, cy - 1, col);
        m_manager.drawRect(cx - 10, cy - 2, 20, 14, col);
        m_manager.drawLine(cx - 8, cy + 2, cx + 8, cy + 2, col);
        m_manager.drawLine(cx - 8, cy + 6, cx + 8, cy + 6, col);
        m_manager.drawLine(cx - 8, cy + 10, cx + 8, cy + 10, col);
        break;
    case OrbIconType::GarageOpen:
        m_manager.drawLine(cx - 13, cy - 2, cx, cy - 12, col);
        m_manager.drawLine(cx, cy - 12, cx + 13, cy - 2, col);
        m_manager.drawLine(cx - 13, cy - 1, cx, cy - 11, col);
        m_manager.drawLine(cx, cy - 11, cx + 13, cy - 1, col);
        m_manager.drawRect(cx - 10, cy - 2, 20, 14, col);
        m_manager.fillRect(cx - 7, cy + 2, 14, 10, orb.orbBgColor);
        m_manager.fillTriangle(cx, cy + 1, cx - 5, cy + 10, cx + 5, cy + 10, col);
        break;
    case OrbIconType::Flame:
        m_manager.fillCircle(cx, cy + 4, 7, col);
        m_manager.fillTriangle(cx - 7, cy + 3, cx + 7, cy + 3, cx, cy - 12, col);
        m_manager.fillCircle(cx, cy + 6, 3, orb.orbBgColor);
        m_manager.fillTriangle(cx - 3, cy + 5, cx + 3, cy + 5, cx, cy - 2, orb.orbBgColor);
        break;
    case OrbIconType::Printer:
        m_manager.fillRect(cx - 8, cy - 11, 16, 8, col);
        m_manager.fillTriangle(cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 5, col);
        m_manager.fillRect(cx - 12, cy + 9, 24, 3, col);
        break;
    case OrbIconType::Temp:
        m_manager.drawRect(cx - 3, cy - 12, 6, 16, col);
        m_manager.fillCircle(cx, cy + 7, 5, col);
        m_manager.fillRect(cx - 1, cy - 5, 2, 11, col);
        break;
    case OrbIconType::Drop:
        m_manager.fillCircle(cx, cy + 4, 7, col);
        m_manager.fillTriangle(cx - 7, cy + 2, cx + 7, cy + 2, cx, cy - 12, col);
        break;
    case OrbIconType::Air:
        for (int row = -6; row <= 6; row += 6) {
            m_manager.drawLine(cx - 12, cy + row, cx - 4, cy + row - 2, col);
            m_manager.drawLine(cx - 4, cy + row - 2, cx + 4, cy + row + 2, col);
            m_manager.drawLine(cx + 4, cy + row + 2, cx + 12, cy + row, col);
            m_manager.drawLine(cx - 12, cy + row + 1, cx - 4, cy + row - 1, col);
            m_manager.drawLine(cx - 4, cy + row - 1, cx + 4, cy + row + 3, col);
            m_manager.drawLine(cx + 4, cy + row + 3, cx + 12, cy + row + 1, col);
        }
        break;
    case OrbIconType::Shield:
        m_manager.drawLine(cx - 10, cy - 9, cx + 10, cy - 9, col);
        m_manager.drawLine(cx - 10, cy - 9, cx - 10, cy + 1, col);
        m_manager.drawLine(cx + 10, cy - 9, cx + 10, cy + 1, col);
        m_manager.drawLine(cx - 10, cy + 1, cx, cy + 12, col);
        m_manager.drawLine(cx + 10, cy + 1, cx, cy + 12, col);
        m_manager.drawLine(cx - 4, cy + 1, cx - 1, cy + 4, col);
        m_manager.drawLine(cx - 1, cy + 4, cx + 5, cy - 3, col);
        break;
    case OrbIconType::Sun:
        m_manager.fillCircle(cx, cy, 6, col);
        m_manager.drawLine(cx, cy - 12, cx, cy - 9, col);
        m_manager.drawLine(cx, cy + 9, cx, cy + 12, col);
        m_manager.drawLine(cx - 12, cy, cx - 9, cy, col);
        m_manager.drawLine(cx + 9, cy, cx + 12, cy, col);
        m_manager.drawLine(cx - 9, cy - 9, cx - 6, cy - 6, col);
        m_manager.drawLine(cx + 6, cy + 6, cx + 9, cy + 9, col);
        m_manager.drawLine(cx - 9, cy + 9, cx - 6, cy + 6, col);
        m_manager.drawLine(cx + 6, cy - 6, cx + 9, cy - 9, col);
        break;
    case OrbIconType::Moon:
        m_manager.fillCircle(cx, cy, 9, col);
        m_manager.fillCircle(cx + 5, cy - 3, 8, orb.orbBgColor);
        break;
    case OrbIconType::Tv:
        m_manager.drawRect(cx - 12, cy - 9, 24, 15, col);
        m_manager.drawRect(cx - 11, cy - 8, 22, 13, col);
        m_manager.fillRect(cx - 2, cy + 6, 4, 4, col);
        m_manager.fillRect(cx - 7, cy + 10, 14, 2, col);
        break;
    case OrbIconType::Server:
        m_manager.drawRect(cx - 11, cy - 10, 22, 9, col);
        m_manager.drawRect(cx - 11, cy + 2, 22, 9, col);
        m_manager.fillCircle(cx - 6, cy - 6, 2, col);
        m_manager.fillCircle(cx - 6, cy + 6, 2, col);
        m_manager.drawLine(cx, cy - 6, cx + 7, cy - 6, col);
        m_manager.drawLine(cx, cy + 6, cx + 7, cy + 6, col);
        break;
    case OrbIconType::Battery:
        m_manager.drawRect(cx - 12, cy - 6, 21, 13, col);
        m_manager.fillRect(cx + 9, cy - 3, 3, 7, col);
        m_manager.fillRect(cx - 9, cy - 3, 5, 7, col);
        m_manager.fillRect(cx - 2, cy - 3, 5, 7, col);
        break;
    case OrbIconType::Lock:
        m_manager.drawCircle(cx, cy - 4, 6, col);
        m_manager.fillRect(cx - 8, cy - 2, 16, 13, col);
        m_manager.fillCircle(cx, cy + 4, 2, orb.orbBgColor);
        break;
    case OrbIconType::Unlock:
        m_manager.drawCircle(cx + 3, cy - 6, 6, col);
        m_manager.fillRect(cx - 8, cy - 2, 16, 13, col);
        m_manager.fillCircle(cx, cy + 4, 2, orb.orbBgColor);
        break;
    case OrbIconType::Alert:
        m_manager.fillTriangle(cx, cy - 11, cx - 12, cy + 10, cx + 12, cy + 10, col);
        m_manager.fillRect(cx - 1, cy - 4, 3, 7, orb.orbBgColor);
        m_manager.fillRect(cx - 1, cy + 5, 3, 3, orb.orbBgColor);
        break;
    case OrbIconType::None:
        break;
    }
}

void MQTTWidget::drawPageDots(const OrbConfig &orb) {
    clearBandArea(m_manager, DOTS_CLEAR_TOP, DOTS_CLEAR_BOTTOM, true, orb.orbBgColor);

    if (orb.pageCount < 2 || orb.pageCount > 10) {
        return;
    }

    int spacing = 12;
    int totalW = (orb.pageCount - 1) * spacing;
    int startX = ScreenCenterX - totalW / 2;
    for (int i = 0; i < orb.pageCount; i++) {
        int dx = startX + i * spacing;
        if (i == orb.pageIndex) {
            m_manager.fillCircle(dx, DOTS_CY, 4, TFT_WHITE);
        } else {
            m_manager.fillCircle(dx, DOTS_CY, 2, TFT_DARKGREY);
        }
    }
}

void MQTTWidget::drawGraphBand(const OrbConfig &orb, const std::vector<float> &points) {
    m_manager.fillRect(GRAPH_X - GRAPH_PAD, GRAPH_Y - GRAPH_PAD, GRAPH_W + GRAPH_PAD * 2, GRAPH_H + GRAPH_PAD * 2, orb.orbBgColor);

    if (orb.graphType == OrbGraphType::None || points.empty()) {
        return;
    }

    float yMin = points[0];
    float yMax = points[0];
    for (float v : points) {
        if (v < yMin) {
            yMin = v;
        }
        if (v > yMax) {
            yMax = v;
        }
    }
    if (!orb.hasGraphMin && orb.hasGraphRefLo && orb.graphRefLo < yMin) {
        yMin = orb.graphRefLo;
    }
    if (!orb.hasGraphMax && orb.hasGraphRefHi && orb.graphRefHi > yMax) {
        yMax = orb.graphRefHi;
    }
    if (orb.hasGraphMin) {
        yMin = orb.graphMin;
    }
    if (orb.hasGraphMax) {
        yMax = orb.graphMax;
    }

    if (yMax - yMin < 0.01f) {
        yMin -= 1.0f;
        yMax += 1.0f;
    } else if (!orb.hasGraphMin && !orb.hasGraphMax) {
        float pad = (yMax - yMin) * 0.08f;
        yMin -= pad;
        yMax += pad;
    }

    auto mapY = [&](float val) -> int {
        float norm = (val - yMin) / (yMax - yMin);
        norm = constrain(norm, 0.0f, 1.0f);
        return GRAPH_Y + GRAPH_H - static_cast<int>(roundf(norm * static_cast<float>(GRAPH_H)));
    };

    auto drawRefLine = [&](float refVal) {
        if (refVal < yMin || refVal > yMax) {
            return;
        }
        int ry = mapY(refVal);
        for (int x = GRAPH_X; x < GRAPH_X + GRAPH_W; x += 6) {
            int segEnd = min(x + 2, GRAPH_X + GRAPH_W);
            m_manager.drawLine(x, ry, segEnd, ry, orb.graphRefColor);
        }
    };
    if (orb.hasGraphRefLo) {
        drawRefLine(orb.graphRefLo);
    }
    if (orb.hasGraphRefHi) {
        drawRefLine(orb.graphRefHi);
    }

    uint16_t gcol = orb.hasCustomGraphColor ? orb.graphColor : orb.orbTextColor;
    size_t n = points.size();

    if (orb.graphType == OrbGraphType::Line) {
        if (n == 1) {
            int y = mapY(points[0]);
            m_manager.drawLine(GRAPH_X, y, GRAPH_X + GRAPH_W, y, gcol);
            m_manager.drawLine(GRAPH_X, y + 1, GRAPH_X + GRAPH_W, y + 1, gcol);
            m_manager.fillCircle(GRAPH_X + GRAPH_W, y, 3, gcol);
            return;
        }
        int prevX = GRAPH_X;
        int prevY = mapY(points[0]);
        for (size_t i = 1; i < n; i++) {
            int x = GRAPH_X + static_cast<int>(roundf((static_cast<float>(i) * static_cast<float>(GRAPH_W)) / static_cast<float>(n - 1)));
            int y = mapY(points[i]);
            m_manager.drawLine(prevX, prevY, x, y, gcol);
            m_manager.drawLine(prevX, prevY + 1, x, y + 1, gcol);
            prevX = x;
            prevY = y;
        }
        m_manager.fillCircle(prevX, prevY, 3, gcol);
    } else if (orb.graphType == OrbGraphType::Bar) {
        int bottom = GRAPH_Y + GRAPH_H;
        float slotW = static_cast<float>(GRAPH_W) / static_cast<float>(n);
        int barW = max(1, static_cast<int>(floorf(slotW)) - 1);
        for (size_t i = 0; i < n; i++) {
            int bx = GRAPH_X + static_cast<int>(floorf(static_cast<float>(i) * slotW));
            int topY = mapY(points[i]);
            int barH = max(2, bottom - topY);
            m_manager.fillRect(bx, bottom - barH, barW, barH, gcol);
        }
    }
}

void MQTTWidget::invalidateDrawnState() {
    for (int i = 0; i < NUM_SCREENS; i++) {
        m_drawnState[i].valid = false;
    }
}

// Setup method
void MQTTWidget::setup() {
    invalidateDrawnState();
    lastReconnectAttempt = 0; // Allow immediate reconnect if broker dropped while on another widget
}

// Update method
void MQTTWidget::update(bool force) {
    if (!mqttClient.connected()) {
        reconnect();
    }
    mqttClient.loop(); // Keep-alive + process first incoming packet
    // Drain any burst of queued MQTT packets (e.g. setup JSON + 5 orb payloads on page switch)
    // immediately instead of waiting for subsequent loop iterations.
    for (int drained = 0; mqttClient.connected() && wifiClient.available() > 0 && drained < 16; drained++) {
        mqttClient.loop();
    }

    unsigned long now = millis();

    // Flush deferred setup draws after grace window expires
    if (m_everDrawn && m_setupDrawDeadline != 0 && static_cast<long>(now - m_setupDrawDeadline) >= 0) {
        m_setupDrawDeadline = 0;
        requestDraw();
    }

    // Periodic live HTTP snapshot refresh
    if (m_everDrawn) {
        for (auto &orb : orbConfigs) {
            if (!orb.imgUrl.isEmpty() && orb.imgRefreshSec > 0 && !orb.imgFetchInFlight) {
                if (orb.lastImgFetchMs == 0 || (now - orb.lastImgFetchMs) >= orb.imgRefreshSec * 1000UL) {
                    queueImageFetch(orb);
                }
            }
        }
    }
}

// Draw method: Draws all orbs on force, or 1 dirty orb per loop pass to keep buttons responsive
void MQTTWidget::draw(bool force) {
    m_everDrawn = true;

    if (force) {
        invalidateDrawnState();
        m_setupDrawDeadline = 0;
        for (auto &orb : orbConfigs) {
            orb.imgDisplayed = false;
            drawOrb(orb.orbid, true);
            orb.dirty = false;
            if (!orb.imgUrl.isEmpty() && !orb.imgDisplayed && !orb.imgFetchInFlight) {
                queueImageFetch(orb);
            }
        }
        return;
    }

    bool drewOne = false;
    bool moreDirty = false;
    for (auto &orb : orbConfigs) {
        if (orb.dirty && (orb.hasValue || m_setupDrawDeadline == 0)) {
            if (!drewOne) {
                drawOrb(orb.orbid, false);
                orb.dirty = false;
                drewOne = true;
            } else {
                moreDirty = true;
                break;
            }
        }
    }
    if (moreDirty) {
        requestDraw();
    }
}

// ChangeMode method
void MQTTWidget::changeMode() {
    draw(true);
}

// Callback function for MQTT messages
void MQTTWidget::callback(char *topic, byte *payload, unsigned int length) {
    if (topic == nullptr || (payload == nullptr && length > 0) || length > 8192) {
        Log.warningln("Ignoring invalid MQTT message (len=%u)", length);
        return;
    }

    auto payloadToString = [&]() -> String {
        String s;
        if (length > 0 && s.reserve(length)) {
            s.concat(reinterpret_cast<const char *>(payload), length);
        }
        return s;
    };

    String receivedTopic = String(topic);
    Log.traceln("Message arrived [%s] (%u bytes)", receivedTopic.c_str(), length);

    if (!mqttSetupTopic.empty() && receivedTopic.equals(mqttSetupTopic.c_str())) {
        handleSetupMessage(payloadToString());
        return;
    }

    JsonDocument dataDoc;
    bool jsonParsed = false;
    bool jsonValid = false;
    bool matchedAny = false;
    String plainMessage;
    bool plainMessageReady = false;

    for (auto &orb : orbConfigs) {
        if (!orb.topicSrc.equals(receivedTopic)) {
            continue;
        }
        matchedAny = true;

        if (orb.jsonField.length() > 0) {
            if (!jsonParsed) {
                DeserializationError dataError = deserializeJson(dataDoc, payload, length);
                jsonParsed = true;
                jsonValid = !dataError;
                if (dataError) {
                    Log.errorln("Failed to parse data JSON: %s", dataError.c_str());
                }
            }
            if (!jsonValid) {
                continue;
            }

            JsonVariant fieldValue = dataDoc.as<JsonVariant>();
            std::string pathStr(orb.jsonField.c_str());
            size_t start = 0;
            bool pathOk = true;

            while (start <= pathStr.size() && !fieldValue.isNull()) {
                size_t dot = pathStr.find('.', start);
                std::string token = (dot == std::string::npos)
                                        ? pathStr.substr(start)
                                        : pathStr.substr(start, dot - start);

                size_t bracket = token.find('[');
                if (bracket != std::string::npos) {
                    std::string key = token.substr(0, bracket);
                    fieldValue = fieldValue[key.c_str()];
                    int index = atoi(token.c_str() + bracket + 1);
                    if (fieldValue.is<JsonArray>() && index >= 0) {
                        fieldValue = fieldValue[index];
                    } else {
                        Log.errorln("Error: Expected an array for %s", key.c_str());
                        pathOk = false;
                        break;
                    }
                } else {
                    fieldValue = fieldValue[token.c_str()];
                }

                if (dot == std::string::npos) {
                    break;
                }
                start = dot + 1;
            }

            if (pathOk && !fieldValue.isNull()) {
                bool changed = !orb.hasValue;
                bool triggerImgFetch = false;

                if (fieldValue.is<JsonObject>()) {
                    JsonObject obj = fieldValue.as<JsonObject>();
                    if (!obj["val"].isNull()) {
                        String v = variantToString(obj["val"]);
                        if (orb.currentValue != v) {
                            orb.currentValue = v;
                            changed = true;
                        }
                    }
                    if (!obj["sub"].isNull()) {
                        String s = variantToString(obj["sub"]);
                        if (orb.currentSub != s) {
                            orb.currentSub = s;
                            changed = true;
                        }
                    }
                    if (obj["desc"].is<const char *>()) {
                        String d = obj["desc"].as<String>();
                        if (orb.orbdesc != d) {
                            orb.orbdesc = d;
                            changed = true;
                        }
                    }
                    if (obj["unit"].is<const char *>()) {
                        String u = obj["unit"].as<String>();
                        if (orb.orbvalunit != u) {
                            orb.orbvalunit = u;
                            changed = true;
                        }
                    }
                    if (obj["bg"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["bg"].as<String>());
                        if (orb.orbBgColor != c) {
                            orb.orbBgColor = c;
                            changed = true;
                        }
                    }
                    if (obj["txt"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["txt"].as<String>());
                        if (orb.orbTextColor != c) {
                            orb.orbTextColor = c;
                            changed = true;
                        }
                    }
                    if (obj["desccol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["desccol"].as<String>());
                        if (orb.orbDescColor != c) {
                            orb.orbDescColor = c;
                            changed = true;
                        }
                    }
                    if (obj["subcol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["subcol"].as<String>());
                        if (orb.orbSubColor != c) {
                            orb.orbSubColor = c;
                            changed = true;
                        }
                    }
                    if (!obj["valsize"].isNull()) {
                        int s = constrain(obj["valsize"].as<int>(), 6, 200);
                        if (orb.orbsize != s) {
                            orb.orbsize = s;
                            changed = true;
                        }
                    }
                    if (!obj["descsize"].isNull()) {
                        int s = constrain(obj["descsize"].as<int>(), 6, 200);
                        if (orb.orbDescSize != s) {
                            orb.orbDescSize = s;
                            changed = true;
                        }
                    }
                    if (!obj["subsize"].isNull()) {
                        int s = constrain(obj["subsize"].as<int>(), 6, 200);
                        if (orb.orbSubSize != s) {
                            orb.orbSubSize = s;
                            changed = true;
                        }
                    }
                    if (obj["ypostxt"].is<int>()) {
                        int y = constrain(obj["ypostxt"].as<int>(), 0, ScreenHeight);
                        if (orb.ypostxt != y) {
                            orb.ypostxt = y;
                            changed = true;
                        }
                    }
                    if (obj["yposval"].is<int>()) {
                        int y = constrain(obj["yposval"].as<int>(), 0, ScreenHeight);
                        if (orb.yposval != y) {
                            orb.yposval = y;
                            changed = true;
                        }
                    }
                    if (obj["ypossub"].is<int>()) {
                        int y = constrain(obj["ypossub"].as<int>(), 0, ScreenHeight);
                        if (orb.ypossub != y) {
                            orb.ypossub = y;
                            changed = true;
                        }
                    }
                    if (obj["font"].is<const char *>()) {
                        TTF_Font f = getFontFromString(obj["font"].as<String>());
                        if (orb.valueFont != f) {
                            orb.valueFont = f;
                            changed = true;
                        }
                    }

                    // Built-in vector icon
                    if (obj["icon"].is<const char *>()) {
                        OrbIconType ic = getIconTypeFromString(obj["icon"].as<String>());
                        if (orb.iconType != ic) {
                            orb.iconType = ic;
                            changed = true;
                        }
                    }
                    if (obj["iconcol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["iconcol"].as<String>());
                        if (!orb.hasCustomIconColor || orb.iconColor != c) {
                            orb.iconColor = c;
                            orb.hasCustomIconColor = true;
                            changed = true;
                        }
                    }

                    // Page indicator dots
                    if (obj["page"].is<int>()) {
                        int p = obj["page"].as<int>();
                        if (orb.pageIndex != p) {
                            orb.pageIndex = p;
                            changed = true;
                        }
                    }
                    if (obj["pages"].is<int>()) {
                        int pc = constrain(obj["pages"].as<int>(), 0, 10);
                        if (orb.pageCount != pc) {
                            orb.pageCount = pc;
                            changed = true;
                        }
                    }

                    // Rim arc fields
                    if (obj["arc"].is<float>() || obj["arc"].is<int>()) {
                        float a = obj["arc"].as<float>();
                        if (fabsf(orb.arcPercent - a) > 0.05f) {
                            orb.arcPercent = a;
                            changed = true;
                        }
                    } else if (obj["arc"].is<const char *>()) {
                        if (orb.arcPercent >= 0.0f) {
                            orb.arcPercent = -1.0f;
                            changed = true;
                        }
                    }
                    if (obj["arccol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["arccol"].as<String>());
                        if (!orb.hasCustomArcColor || orb.arcColor != c) {
                            orb.arcColor = c;
                            orb.hasCustomArcColor = true;
                            changed = true;
                        }
                    }
                    if (obj["arcbg"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["arcbg"].as<String>());
                        if (orb.arcBgColor != c) {
                            orb.arcBgColor = c;
                            changed = true;
                        }
                    }

                    // Zoned analog dial gauge
                    if (!obj["dial"].isNull()) {
                        if (applyDialJson(orb, obj["dial"])) {
                            changed = true;
                        }
                    }

                    // Sparkline / bar graph fields
                    if (obj["graph"].is<const char *>()) {
                        OrbGraphType gt = getGraphTypeFromString(obj["graph"].as<String>());
                        if (orb.graphType != gt) {
                            orb.graphType = gt;
                            changed = true;
                        }
                        if (gt == OrbGraphType::None && orb.hasExplicitPoints) {
                            orb.hasExplicitPoints = false;
                            orb.graphPoints.clear();
                            changed = true;
                        }
                    }
                    if (obj["gcol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["gcol"].as<String>());
                        if (!orb.hasCustomGraphColor || orb.graphColor != c) {
                            orb.graphColor = c;
                            orb.hasCustomGraphColor = true;
                            changed = true;
                        }
                    }
                    if (obj["grefcol"].is<const char *>()) {
                        uint16_t c = getColorFromString(obj["grefcol"].as<String>());
                        if (orb.graphRefColor != c) {
                            orb.graphRefColor = c;
                            changed = true;
                        }
                    }
                    if (obj["gmin"].is<float>() || obj["gmin"].is<int>()) {
                        float v = obj["gmin"].as<float>();
                        if (!orb.hasGraphMin || fabsf(orb.graphMin - v) > 0.001f) {
                            orb.hasGraphMin = true;
                            orb.graphMin = v;
                            changed = true;
                        }
                    } else if (obj["gmin"].is<const char *>() || obj["gmin"].is<bool>()) {
                        if (orb.hasGraphMin) {
                            orb.hasGraphMin = false;
                            changed = true;
                        }
                    }
                    if (obj["gmax"].is<float>() || obj["gmax"].is<int>()) {
                        float v = obj["gmax"].as<float>();
                        if (!orb.hasGraphMax || fabsf(orb.graphMax - v) > 0.001f) {
                            orb.hasGraphMax = true;
                            orb.graphMax = v;
                            changed = true;
                        }
                    } else if (obj["gmax"].is<const char *>() || obj["gmax"].is<bool>()) {
                        if (orb.hasGraphMax) {
                            orb.hasGraphMax = false;
                            changed = true;
                        }
                    }
                    if (obj["greflo"].is<float>() || obj["greflo"].is<int>()) {
                        float v = obj["greflo"].as<float>();
                        if (!orb.hasGraphRefLo || fabsf(orb.graphRefLo - v) > 0.001f) {
                            orb.hasGraphRefLo = true;
                            orb.graphRefLo = v;
                            changed = true;
                        }
                    } else if (obj["greflo"].is<const char *>() || obj["greflo"].is<bool>()) {
                        if (orb.hasGraphRefLo) {
                            orb.hasGraphRefLo = false;
                            changed = true;
                        }
                    }
                    if (obj["grefhi"].is<float>() || obj["grefhi"].is<int>()) {
                        float v = obj["grefhi"].as<float>();
                        if (!orb.hasGraphRefHi || fabsf(orb.graphRefHi - v) > 0.001f) {
                            orb.hasGraphRefHi = true;
                            orb.graphRefHi = v;
                            changed = true;
                        }
                    } else if (obj["grefhi"].is<const char *>() || obj["grefhi"].is<bool>()) {
                        if (orb.hasGraphRefHi) {
                            orb.hasGraphRefHi = false;
                            changed = true;
                        }
                    }
                    if (obj["points"].is<JsonArray>()) {
                        std::vector<float> newPts;
                        JsonArray arr = obj["points"].as<JsonArray>();
                        newPts.reserve(min<size_t>(arr.size(), MAX_GRAPH_POINTS));
                        size_t skip = (arr.size() > MAX_GRAPH_POINTS) ? (arr.size() - MAX_GRAPH_POINTS) : 0;
                        size_t idx = 0;
                        for (JsonVariant item : arr) {
                            if (idx++ < skip) {
                                continue;
                            }
                            newPts.push_back(item.as<float>());
                        }
                        if (!orb.hasExplicitPoints || !floatVectorsEqual(orb.graphPoints, newPts)) {
                            orb.hasExplicitPoints = true;
                            orb.graphPoints = std::move(newPts);
                            changed = true;
                        }
                    } else if (obj["points"].is<const char *>()) {
                        if (orb.hasExplicitPoints) {
                            orb.hasExplicitPoints = false;
                            orb.graphPoints.clear();
                            changed = true;
                        }
                    }

                    // LittleFS JPEG or live HTTP JPEG snapshot
                    if (obj["img"].is<const char *>()) {
                        String p = obj["img"].as<String>();
                        if (p.equalsIgnoreCase("none")) {
                            p = "";
                        }
                        if (orb.imgPath != p) {
                            orb.imgPath = p;
                            changed = true;
                        }
                    }
                    if (obj["imgx"].is<int>()) {
                        int v = obj["imgx"].as<int>();
                        if (orb.imgX != v) {
                            orb.imgX = v;
                            changed = true;
                        }
                    }
                    if (obj["imgy"].is<int>()) {
                        int v = obj["imgy"].as<int>();
                        if (orb.imgY != v) {
                            orb.imgY = v;
                            changed = true;
                        }
                    }
                    if (obj["imgscale"].is<int>()) {
                        uint8_t s = sanitizeJpgScale(obj["imgscale"].as<int>());
                        if (orb.imgScale != s) {
                            orb.imgScale = s;
                            changed = true;
                        }
                    }
                    if (obj["imgcol"].is<const char *>()) {
                        String cs = obj["imgcol"].as<String>();
                        uint32_t c = cs.isEmpty() || cs.equalsIgnoreCase("none") ? 0 : getColorFromString(cs);
                        if (orb.imgColor != c) {
                            orb.imgColor = c;
                            changed = true;
                        }
                    }
                    if (obj["imgauth"].is<const char *>()) {
                        orb.imgAuth = obj["imgauth"].as<String>();
                    }
                    if (obj["imgrefresh"].is<int>()) {
                        int r = max(0, obj["imgrefresh"].as<int>());
                        orb.imgRefreshSec = static_cast<unsigned long>(r);
                    }
                    if (obj["imgurl"].is<const char *>()) {
                        String u = obj["imgurl"].as<String>();
                        if (u.equalsIgnoreCase("none")) {
                            u = "";
                        }
                        if (orb.imgUrl != u) {
                            if (orb.imgGen) {
                                orb.imgGen->fetch_add(1);
                            }
                            orb.imgUrl = u;
                            orb.lastImgFetchMs = 0;
                            orb.imgFetchInFlight = false;
                            orb.imgDisplayed = false;
                            orb.imgData.reset();
                            changed = true;
                            if (!orb.imgUrl.isEmpty()) {
                                triggerImgFetch = true;
                            }
                        }
                    }
                } else {
                    String extractedValue = variantToString(fieldValue);
                    if (orb.currentValue != extractedValue) {
                        orb.currentValue = extractedValue;
                        changed = true;
                    }
                }

                orb.hasValue = true;
                size_t prevAutoSize = getEffectiveGraphPoints(orb).size();
                recordAutoHistory(orb);
                if (getEffectiveGraphPoints(orb).size() != prevAutoSize) {
                    changed = true;
                }

                if (triggerImgFetch) {
                    queueImageFetch(orb);
                }

                if (changed || orb.dirty) {
                    orb.dirty = true;
                    Log.traceln("Parsed %s : %s", orb.jsonField.c_str(), orb.currentValue.c_str());
                    if (m_everDrawn) {
                        requestDraw();
                    }
                } else {
                    Log.traceln("No change detected for field: %s", orb.jsonField.c_str());
                }
            } else if (pathOk) {
                Log.warningln("JSON field '%s' not found in payload.", orb.jsonField.c_str());
            }
        } else {
            if (!plainMessageReady) {
                plainMessage = payloadToString();
                plainMessageReady = true;
            }
            bool changed = !orb.hasValue || (orb.currentValue != plainMessage);
            orb.currentValue = plainMessage;
            orb.hasValue = true;
            size_t prevAutoSize = getEffectiveGraphPoints(orb).size();
            recordAutoHistory(orb);
            if (getEffectiveGraphPoints(orb).size() != prevAutoSize) {
                changed = true;
            }
            if (changed || orb.dirty) {
                orb.dirty = true;
                Log.traceln("Updated data for %s : %s", receivedTopic.c_str(), plainMessage.c_str());
                if (m_everDrawn) {
                    requestDraw();
                }
            } else {
                Log.traceln("No change detected for topic: %s", receivedTopic.c_str());
            }
        }
    }

    if (!matchedAny) {
        Log.traceln("Received message for unknown topic: %s", receivedTopic.c_str());
    }
}

// Handle setup message to configure orbs
void MQTTWidget::handleSetupMessage(const String &message) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, message);

    if (error) {
        Log.errorln("Failed to parse setup JSON: %s", error.c_str());
        return;
    }

    std::set<String> oldTopics;
    for (auto &orb : orbConfigs) {
        if (orb.imgGen) {
            orb.imgGen->fetch_add(1);
        }
        if (!orb.topicSrc.isEmpty()) {
            oldTopics.insert(orb.topicSrc);
        }
    }

    orbConfigs.clear();

    JsonArray orbs = doc["orbs"].as<JsonArray>();
    bool anyAwaitingValue = false;

    for (JsonObject orbObj : orbs) {
        OrbConfig config;
        config.orbid = orbObj["orbid"].as<int>();
        config.topicSrc = orbObj["topicsrc"].is<const char *>() ? orbObj["topicsrc"].as<String>() : String("");
        config.orbvalunit = orbObj["orbvalunit"].is<const char *>() ? orbObj["orbvalunit"].as<String>() : String("");
        config.orbdesc = orbObj["orbdesc"].is<const char *>() ? orbObj["orbdesc"].as<String>() : String("");
        config.xpostxt = !orbObj["xpostxt"].isNull() ? orbObj["xpostxt"].as<int>() : ScreenCenterX;
        config.ypostxt = !orbObj["ypostxt"].isNull() ? orbObj["ypostxt"].as<int>() : 88;
        config.xposval = !orbObj["xposval"].isNull() ? orbObj["xposval"].as<int>() : ScreenCenterX;
        config.yposval = !orbObj["yposval"].isNull() ? orbObj["yposval"].as<int>() : 145;

        int rawSize = !orbObj["orbsize"].isNull() ? orbObj["orbsize"].as<int>() : 24;
        config.orbsize = constrain(rawSize, 6, 200);
        int rawDescSize = !orbObj["orbdescsize"].isNull() ? orbObj["orbdescsize"].as<int>() : config.orbsize;
        config.orbDescSize = constrain(rawDescSize, 6, 200);
        int rawSubSize = !orbObj["orbsubsize"].isNull() ? orbObj["orbsubsize"].as<int>() : max(6, config.orbDescSize - 2);
        config.orbSubSize = constrain(rawSubSize, 6, 200);
        if (orbObj["font"].is<const char *>()) {
            config.valueFont = getFontFromString(orbObj["font"].as<String>());
        }

        config.xpossub = !orbObj["xpossub"].isNull() ? orbObj["xpossub"].as<int>() : config.xposval;
        config.ypossub = !orbObj["ypossub"].isNull() ? orbObj["ypossub"].as<int>() : (config.yposval + 44);
        config.currentSub = !orbObj["orbsub"].isNull() ? variantToString(orbObj["orbsub"]) : String("");

        String bgColorStr = orbObj["orb-bg"].is<const char *>() ? orbObj["orb-bg"].as<String>() : String("TFT_BLACK");
        String textColorStr = orbObj["orb-textcol"].is<const char *>() ? orbObj["orb-textcol"].as<String>() : String("TFT_WHITE");
        config.orbBgColor = getColorFromString(bgColorStr);
        config.orbTextColor = getColorFromString(textColorStr);
        config.orbDescColor = orbObj["orb-desccol"].is<const char *>() ? getColorFromString(orbObj["orb-desccol"].as<String>()) : config.orbTextColor;
        config.orbSubColor = orbObj["orb-subcol"].is<const char *>() ? getColorFromString(orbObj["orb-subcol"].as<String>()) : config.orbTextColor;

        // Optional vector icon & page dots
        if (orbObj["icon"].is<const char *>()) {
            config.iconType = getIconTypeFromString(orbObj["icon"].as<String>());
        }
        if (orbObj["iconcol"].is<const char *>()) {
            config.iconColor = getColorFromString(orbObj["iconcol"].as<String>());
            config.hasCustomIconColor = true;
        }
        if (orbObj["page"].is<int>()) {
            config.pageIndex = orbObj["page"].as<int>();
        }
        if (orbObj["pages"].is<int>()) {
            config.pageCount = constrain(orbObj["pages"].as<int>(), 0, 10);
        }

        // Optional rim arc & dial defaults
        config.arcBgColor = orbObj["arcbg"].is<const char *>() ? getColorFromString(orbObj["arcbg"].as<String>()) : DEFAULT_ARC_BG;
        if (orbObj["arc"].is<float>() || orbObj["arc"].is<int>()) {
            config.arcPercent = orbObj["arc"].as<float>();
        }
        if (orbObj["arccol"].is<const char *>()) {
            config.arcColor = getColorFromString(orbObj["arccol"].as<String>());
            config.hasCustomArcColor = true;
        }
        if (!orbObj["dial"].isNull()) {
            applyDialJson(config, orbObj["dial"]);
        }

        // Optional graph defaults
        if (orbObj["graph"].is<const char *>()) {
            config.graphType = getGraphTypeFromString(orbObj["graph"].as<String>());
        }
        if (orbObj["gcol"].is<const char *>()) {
            config.graphColor = getColorFromString(orbObj["gcol"].as<String>());
            config.hasCustomGraphColor = true;
        }
        if (orbObj["grefcol"].is<const char *>()) {
            config.graphRefColor = getColorFromString(orbObj["grefcol"].as<String>());
        }
        if (orbObj["gmin"].is<float>() || orbObj["gmin"].is<int>()) {
            config.hasGraphMin = true;
            config.graphMin = orbObj["gmin"].as<float>();
        }
        if (orbObj["gmax"].is<float>() || orbObj["gmax"].is<int>()) {
            config.hasGraphMax = true;
            config.graphMax = orbObj["gmax"].as<float>();
        }
        if (orbObj["greflo"].is<float>() || orbObj["greflo"].is<int>()) {
            config.hasGraphRefLo = true;
            config.graphRefLo = orbObj["greflo"].as<float>();
        }
        if (orbObj["grefhi"].is<float>() || orbObj["grefhi"].is<int>()) {
            config.hasGraphRefHi = true;
            config.graphRefHi = orbObj["grefhi"].as<float>();
        }
        if (orbObj["points"].is<JsonArray>()) {
            JsonArray arr = orbObj["points"].as<JsonArray>();
            config.hasExplicitPoints = true;
            size_t skip = (arr.size() > MAX_GRAPH_POINTS) ? (arr.size() - MAX_GRAPH_POINTS) : 0;
            size_t idx = 0;
            for (JsonVariant item : arr) {
                if (idx++ < skip) {
                    continue;
                }
                config.graphPoints.push_back(item.as<float>());
            }
        }

        // Optional LittleFS / HTTP JPEG image defaults
        if (orbObj["img"].is<const char *>()) {
            String p = orbObj["img"].as<String>();
            if (!p.equalsIgnoreCase("none")) {
                config.imgPath = p;
            }
        }
        if (orbObj["imgurl"].is<const char *>()) {
            String u = orbObj["imgurl"].as<String>();
            if (!u.equalsIgnoreCase("none")) {
                config.imgUrl = u;
            }
        }
        if (orbObj["imgauth"].is<const char *>()) {
            config.imgAuth = orbObj["imgauth"].as<String>();
        }
        if (orbObj["imgx"].is<int>()) {
            config.imgX = orbObj["imgx"].as<int>();
        }
        if (orbObj["imgy"].is<int>()) {
            config.imgY = orbObj["imgy"].as<int>();
        }
        if (orbObj["imgscale"].is<int>()) {
            config.imgScale = sanitizeJpgScale(orbObj["imgscale"].as<int>());
        }
        if (orbObj["imgcol"].is<const char *>()) {
            String cs = orbObj["imgcol"].as<String>();
            if (!cs.isEmpty() && !cs.equalsIgnoreCase("none")) {
                config.imgColor = getColorFromString(cs);
            }
        }
        if (orbObj["imgrefresh"].is<int>()) {
            config.imgRefreshSec = static_cast<unsigned long>(max(0, orbObj["imgrefresh"].as<int>()));
        }

        // Parse "jsonfield" (optional)
        if (orbObj["jsonfield"].is<const char *>()) {
            config.jsonField = orbObj["jsonfield"].as<String>();
        } else {
            config.jsonField = "";
        }

        JsonVariant initVal = !orbObj["val"].isNull() ? orbObj["val"] : orbObj["orbval"];
        if (!initVal.isNull()) {
            config.currentValue = variantToString(initVal);
            config.hasValue = true;
            recordAutoHistory(config);
        } else if (config.topicSrc.isEmpty()) {
            config.hasValue = true;
        } else {
            anyAwaitingValue = true;
        }

        config.dirty = true;
        orbConfigs.push_back(config);
        Log.infoln("Configured Orb: %d -> %s", config.orbid, config.orbdesc.c_str());
    }

    buttonTopic = doc["buttontopic"].is<const char *>() ? doc["buttontopic"].as<String>() : String("");

    m_buttonLabels.clear();
    JsonObject labelsObj = doc["buttonlabels"].is<JsonObject>()
                               ? doc["buttonlabels"].as<JsonObject>()
                               : doc["buttonLabels"].as<JsonObject>();
    if (!labelsObj.isNull()) {
        for (JsonPair kv : labelsObj) {
            if (kv.value().is<const char *>()) {
                String key = kv.key().c_str();
                key.toLowerCase();
                String val = kv.value().as<const char *>();
                val.trim();
                if (!val.isEmpty()) {
                    m_buttonLabels[key] = val;
                }
            }
        }
    }

    syncSubscriptions(oldTopics);

    for (auto &orb : orbConfigs) {
        if (!orb.imgUrl.isEmpty()) {
            queueImageFetch(orb);
        }
    }

    if (m_everDrawn) {
        for (const auto &orb : orbConfigs) {
            if (orb.hasValue) {
                requestDraw();
                break;
            }
        }
    }
    m_setupDrawDeadline = anyAwaitingValue ? (millis() + SETUP_DRAW_GRACE_MS) : 0;
}

void MQTTWidget::subscribeToOrbs() {
    if (!mqttClient.connected()) {
        return;
    }
    std::set<String> uniqueTopics;
    for (const auto &orb : orbConfigs) {
        if (!orb.topicSrc.isEmpty()) {
            uniqueTopics.insert(orb.topicSrc);
        }
    }
    for (const auto &topic : uniqueTopics) {
        bool success = mqttClient.subscribe(topic.c_str());
        if (success) {
            Log.traceln("Subscribed to topic: %s", topic.c_str());
        } else {
            Log.warningln("Failed to subscribe to topic: %s", topic.c_str());
        }
    }
}

void MQTTWidget::syncSubscriptions(const std::set<String> &oldTopics) {
    if (!mqttClient.connected()) {
        return;
    }

    std::set<String> newTopics;
    std::set<String> needRetainedTopics;
    for (const auto &orb : orbConfigs) {
        if (!orb.topicSrc.isEmpty()) {
            newTopics.insert(orb.topicSrc);
            if (!orb.hasValue) {
                needRetainedTopics.insert(orb.topicSrc);
            }
        }
    }

    for (const auto &topic : oldTopics) {
        if (newTopics.find(topic) == newTopics.end()) {
            mqttClient.unsubscribe(topic.c_str());
        }
    }

    for (const auto &topic : newTopics) {
        bool wasSubscribed = (oldTopics.find(topic) != oldTopics.end());
        bool needsRetained = (needRetainedTopics.find(topic) != needRetainedTopics.end());
        if (!wasSubscribed) {
            if (mqttClient.subscribe(topic.c_str())) {
                Log.traceln("Subscribed to topic: %s", topic.c_str());
            } else {
                Log.warningln("Failed to subscribe to topic: %s", topic.c_str());
            }
        } else if (needsRetained) {
            mqttClient.unsubscribe(topic.c_str());
            if (mqttClient.subscribe(topic.c_str())) {
                Log.traceln("Resubscribed for retained data: %s", topic.c_str());
            } else {
                Log.warningln("Failed to resubscribe to topic: %s", topic.c_str());
            }
        }
    }
}

#define RECONNECT_INTERVAL 5000
void MQTTWidget::reconnect() {
    if (mqttHost.empty()) {
        return;
    }

    if (!mqttClient.connected()) {
        unsigned long now = millis();
        if (lastReconnectAttempt != 0 && now - lastReconnectAttempt < RECONNECT_INTERVAL) {
            return;
        }

        Log.traceln("Attempting MQTT connection...");
        lastReconnectAttempt = now;

        mqttClient.setServer(mqttHost.c_str(), mqttPort);

        String clientId = "MQTTWidgetClient-";
        clientId += String(random(0xffff), HEX);

        bool connected;

        if (!mqttUser.empty()) {
            connected = mqttClient.connect(clientId.c_str(), mqttUser.c_str(), mqttPass.c_str());
            Log.traceln("Attempting MQTT connection with authentication...");
        } else {
            connected = mqttClient.connect(clientId.c_str());
            Log.traceln("Attempting MQTT connection without authentication...");
        }

        if (connected) {
            wifiClient.setNoDelay(true); // Flush button publish & subscribe packets immediately
            Log.traceln("MQTT connected");
            if (!mqttSetupTopic.empty()) {
                if (mqttClient.subscribe(mqttSetupTopic.c_str())) {
                    Log.traceln("Subscribed to setup topic: %s", mqttSetupTopic.c_str());
                } else {
                    Log.warningln("Failed to subscribe to setup topic: %s", mqttSetupTopic.c_str());
                }
            }
            subscribeToOrbs();
        } else {
            Log.warningln("failed, rc=%d", mqttClient.state());
            Log.warningln("try again in 5 seconds");
        }
    }
}

// Draw a single orb based on orbid, using partial band clears on same-bg updates to avoid flicker
void MQTTWidget::drawOrb(int orbid, bool forceFull) {
    if (orbid < 0 || orbid >= NUM_SCREENS) {
        Log.warningln("Invalid orbid: %d", orbid);
        return;
    }

    OrbConfig *orb = nullptr;
    for (auto &o : orbConfigs) {
        if (o.orbid == orbid) {
            orb = &o;
            break;
        }
    }

    if (orb == nullptr) {
        Log.warningln("Orb not found for orbid: %d", orbid);
        return;
    }

    int descSize = constrain(orb->orbDescSize, 6, 200);
    int valSize = constrain(orb->orbsize, 6, 200);
    int subSize = constrain(orb->orbSubSize, 6, 200);
    String fullVal = orb->currentValue + orb->orbvalunit;
    bool graphActive = (orb->graphType != OrbGraphType::None);
    String effectiveSub = graphActive ? String("") : orb->currentSub;

    int arcSweep = (!orb->dial.enabled && orb->arcPercent >= 0.0f)
                       ? constrain(static_cast<int>(roundf(constrain(orb->arcPercent, 0.0f, 100.0f) * 3.6f)), 0, 360)
                       : -1;
    uint16_t effArcColor = orb->hasCustomArcColor ? orb->arcColor : orb->orbTextColor;
    uint16_t effGraphColor = orb->hasCustomGraphColor ? orb->graphColor : orb->orbTextColor;
    uint16_t effIconColor = orb->hasCustomIconColor ? orb->iconColor : orb->orbTextColor;
    const std::vector<float> &graphPts = getEffectiveGraphPoints(*orb);

    DrawnOrbState &prev = m_drawnState[orbid];

    // Resolve image source (LittleFS path or RAM-buffered HTTP JPEG snapshot)
    String effectiveImgFile;
    bool hasFsImage = (!orb->imgPath.isEmpty() && LittleFS.exists(orb->imgPath));
    bool hasRamImage = (!orb->imgUrl.isEmpty() && orb->imgData && !orb->imgData->empty());
    bool keepDisplayedRamImage = (!forceFull && !hasFsImage && !hasRamImage && !orb->imgUrl.isEmpty() &&
                                  orb->imgDisplayed && prev.valid && prev.hasImage &&
                                  prev.imgFile == orb->imgUrl &&
                                  prev.bgColor == orb->orbBgColor &&
                                  prev.imgX == orb->imgX &&
                                  prev.imgY == orb->imgY &&
                                  prev.imgScale == orb->imgScale &&
                                  prev.imgColor == orb->imgColor &&
                                  prev.imgRevision == orb->imgRevision);
    if (hasFsImage) {
        effectiveImgFile = orb->imgPath;
    } else if (hasRamImage || keepDisplayedRamImage) {
        effectiveImgFile = orb->imgUrl;
    }
    bool hasImage = !effectiveImgFile.isEmpty();

    bool dialChanged = !prev.dial.equals(orb->dial);
    bool arcChanged = (prev.arcSweep != arcSweep) ||
                      (arcSweep >= 0 && (prev.arcColor != effArcColor || prev.arcBgColor != orb->arcBgColor));
    bool rimChanged = dialChanged || arcChanged;
    bool iconChanged = (prev.iconType != orb->iconType) ||
                       (orb->iconType != OrbIconType::None && prev.iconColor != effIconColor);
    bool dotsChanged = (prev.pageIndex != orb->pageIndex || prev.pageCount != orb->pageCount);
    bool imgChanged = (prev.hasImage != hasImage) ||
                      (hasImage && (prev.imgFile != effectiveImgFile ||
                                    prev.imgX != orb->imgX ||
                                    prev.imgY != orb->imgY ||
                                    prev.imgScale != orb->imgScale ||
                                    prev.imgColor != orb->imgColor ||
                                    prev.imgRevision != orb->imgRevision));
    bool graphChanged = (prev.graphType != orb->graphType) ||
                        (graphActive && (prev.graphColor != effGraphColor ||
                                         prev.graphRefColor != orb->graphRefColor ||
                                         prev.hasGraphMin != orb->hasGraphMin ||
                                         prev.hasGraphMax != orb->hasGraphMax ||
                                         prev.hasGraphRefLo != orb->hasGraphRefLo ||
                                         prev.hasGraphRefHi != orb->hasGraphRefHi ||
                                         (orb->hasGraphMin && fabsf(prev.graphMin - orb->graphMin) > 0.001f) ||
                                         (orb->hasGraphMax && fabsf(prev.graphMax - orb->graphMax) > 0.001f) ||
                                         (orb->hasGraphRefLo && fabsf(prev.graphRefLo - orb->graphRefLo) > 0.001f) ||
                                         (orb->hasGraphRefHi && fabsf(prev.graphRefHi - orb->graphRefHi) > 0.001f) ||
                                         !floatVectorsEqual(prev.graphPoints, graphPts)));

    // Skip drawing completely if the physical screen already matches
    if (!forceFull && prev.valid &&
        prev.bgColor == orb->orbBgColor &&
        prev.descColor == orb->orbDescColor &&
        prev.textColor == orb->orbTextColor &&
        prev.subColor == orb->orbSubColor &&
        prev.xpostxt == orb->xpostxt &&
        prev.ypostxt == orb->ypostxt &&
        prev.xposval == orb->xposval &&
        prev.yposval == orb->yposval &&
        prev.xpossub == orb->xpossub &&
        prev.ypossub == orb->ypossub &&
        prev.descSize == descSize &&
        prev.valSize == valSize &&
        prev.subSize == subSize &&
        prev.valueFont == orb->valueFont &&
        prev.desc == orb->orbdesc &&
        prev.valueWithUnit == fullVal &&
        prev.sub == effectiveSub &&
        !rimChanged &&
        !iconChanged &&
        !dotsChanged &&
        !imgChanged &&
        !graphChanged) {
        return;
    }

    m_manager.selectScreen(orbid);

    // Use fast flicker-free partial redraw for live in-place updates on the same card;
    // do a clean full redraw whenever switching pages/cards or toggling graph/subtitle layout.
    bool sameBg = (!forceFull && prev.valid && prev.bgColor == orb->orbBgColor &&
                   ((!hasImage && !prev.hasImage) || keepDisplayedRamImage));
    bool samePositions = (prev.xpostxt == orb->xpostxt && prev.ypostxt == orb->ypostxt &&
                          prev.xposval == orb->xposval && prev.yposval == orb->yposval &&
                          prev.xpossub == orb->xpossub && prev.ypossub == orb->ypossub);
    bool switchedGraphSubMode = ((prev.graphType != OrbGraphType::None) != graphActive);
    bool sameCard = (prev.desc == orb->orbdesc && prev.iconType == orb->iconType &&
                     prev.pageIndex == orb->pageIndex && prev.pageCount == orb->pageCount &&
                     !switchedGraphSubMode);

    if (sameBg && samePositions && sameCard) {
        bool descChanged = (prev.desc != orb->orbdesc || prev.descColor != orb->orbDescColor || prev.descSize != descSize);
        bool valChanged = (prev.valueWithUnit != fullVal || prev.textColor != orb->orbTextColor || prev.valSize != valSize || prev.valueFont != orb->valueFont);
        bool subChanged = (!graphActive) && (prev.sub != effectiveSub || prev.subColor != orb->orbSubColor || prev.subSize != subSize);
        bool hasDesc = !orb->orbdesc.isEmpty() || !prev.desc.isEmpty();
        bool hasVal = !fullVal.isEmpty() || !prev.valueWithUnit.isEmpty();
        bool hasSub = (!graphActive) && (!effectiveSub.isEmpty() || !prev.sub.isEmpty());
        bool hasIcon = (orb->iconType != OrbIconType::None || prev.iconType != OrbIconType::None);
        bool avoidRim = (arcSweep >= 0 || prev.arcSweep >= 0 || orb->dial.enabled || prev.dial.enabled);

        int descTop = 0;
        int descBottom = 0;
        int valTop = 0;
        int valBottom = 0;
        int subTop = 0;
        int subBottom = 0;
        bool partialOk = !(keepDisplayedRamImage && valChanged);

        if (partialOk && descChanged) {
            int maxDescSize = max(descSize, prev.descSize);
            partialOk = computeLineClearBand(orb->ypostxt, maxDescSize, ICON_CY, 28, hasIcon, orb->yposval, max(valSize, prev.valSize), hasVal, descTop, descBottom);
            if (partialOk && hasIcon) {
                descTop = max(descTop, ICON_CLEAR_BOTTOM);
                partialOk = (descBottom > descTop);
            }
            if (partialOk && keepDisplayedRamImage && orb->ypostxt < orb->imgY) {
                descBottom = min(descBottom, orb->imgY);
                partialOk = (descBottom > descTop);
            }
        }
        if (partialOk && valChanged) {
            int maxValSize = max(valSize, prev.valSize);
            int lowerY = graphActive ? (GRAPH_Y + GRAPH_H / 2) : orb->ypossub;
            int lowerSize = graphActive ? GRAPH_H : max(subSize, prev.subSize);
            bool lowerPresent = graphActive || hasSub;
            partialOk = computeLineClearBand(orb->yposval, maxValSize, orb->ypostxt, max(descSize, prev.descSize), hasDesc, lowerY, lowerSize, lowerPresent, valTop, valBottom);
            if (partialOk && graphActive) {
                valBottom = min(valBottom, GRAPH_Y - GRAPH_PAD);
                partialOk = (valBottom > valTop);
            }
        }
        if (partialOk && subChanged) {
            int maxSubSize = max(subSize, prev.subSize);
            partialOk = computeLineClearBand(orb->ypossub, maxSubSize, orb->ypostxt, max(descSize, prev.descSize), hasDesc, orb->yposval, max(valSize, prev.valSize), hasVal, subTop, subBottom);
            if (partialOk) {
                subBottom = min(subBottom, DOTS_CLEAR_TOP);
                if (keepDisplayedRamImage && orb->ypossub > orb->imgY) {
                    subTop = max(subTop, orb->imgY);
                }
                partialOk = (subBottom > subTop);
            }
        }

        if (partialOk) {
            if (iconChanged) {
                drawIconOverlay(*orb);
            }
            if (descChanged) {
                clearBandArea(m_manager, descTop, descBottom, avoidRim, orb->orbBgColor);
                if (!orb->orbdesc.isEmpty()) {
                    m_manager.setFont(DEFAULT_FONT);
                    m_manager.setFontColor(orb->orbDescColor, orb->orbBgColor);
                    m_manager.drawString(orb->orbdesc, orb->xpostxt, orb->ypostxt, static_cast<unsigned int>(descSize), Align::MiddleCenter);
                }
            }
            if (graphActive && graphChanged) {
                drawGraphBand(*orb, graphPts);
            } else if (subChanged) {
                clearBandArea(m_manager, subTop, subBottom, avoidRim, orb->orbBgColor);
                if (!effectiveSub.isEmpty()) {
                    m_manager.setFont(DEFAULT_FONT);
                    m_manager.setFontColor(orb->orbSubColor, orb->orbBgColor);
                    m_manager.drawString(effectiveSub, orb->xpossub, orb->ypossub, static_cast<unsigned int>(subSize), Align::MiddleCenter);
                }
            }
            if (valChanged) {
                clearBandArea(m_manager, valTop, valBottom, avoidRim, orb->orbBgColor);
                if (!fullVal.isEmpty()) {
                    m_manager.setFont(orb->valueFont);
                    m_manager.setFontColor(orb->orbTextColor, orb->orbBgColor);
                    m_manager.drawString(fullVal, orb->xposval, orb->yposval, static_cast<unsigned int>(valSize), Align::MiddleCenter);
                }
            }
            if (dotsChanged) {
                drawPageDots(*orb);
            }
            if (rimChanged) {
                if (orb->dial.enabled) {
                    drawDialOverlay(*orb);
                } else if (arcSweep >= 0) {
                    if (prev.dial.enabled) {
                        clearRimRing(orb->orbBgColor);
                    }
                    drawArcOverlay(*orb, arcSweep);
                } else {
                    clearRimRing(orb->orbBgColor);
                }
            }

            prev.descColor = orb->orbDescColor;
            prev.textColor = orb->orbTextColor;
            prev.subColor = orb->orbSubColor;
            prev.descSize = descSize;
            prev.valSize = valSize;
            prev.subSize = subSize;
            prev.valueFont = orb->valueFont;
            prev.desc = orb->orbdesc;
            prev.valueWithUnit = fullVal;
            prev.sub = effectiveSub;
            prev.iconType = orb->iconType;
            prev.iconColor = effIconColor;
            prev.pageIndex = orb->pageIndex;
            prev.pageCount = orb->pageCount;
            prev.arcSweep = arcSweep;
            prev.arcColor = effArcColor;
            prev.arcBgColor = orb->arcBgColor;
            prev.dial = orb->dial;
            prev.graphType = orb->graphType;
            prev.graphColor = effGraphColor;
            prev.graphRefColor = orb->graphRefColor;
            prev.hasGraphMin = orb->hasGraphMin;
            prev.hasGraphMax = orb->hasGraphMax;
            prev.hasGraphRefLo = orb->hasGraphRefLo;
            prev.hasGraphRefHi = orb->hasGraphRefHi;
            prev.graphMin = orb->graphMin;
            prev.graphMax = orb->graphMax;
            prev.graphRefLo = orb->graphRefLo;
            prev.graphRefHi = orb->graphRefHi;
            prev.graphPoints = graphPts;
            return;
        }
    }

    // Full redraw
    m_manager.fillScreen(orb->orbBgColor);
    if (hasImage) {
        if (hasRamImage && effectiveImgFile == orb->imgUrl) {
            m_manager.drawJpg(orb->imgX, orb->imgY, orb->imgData->data(), orb->imgData->size(), orb->imgScale, orb->imgColor);
            // Release JPEG buffer immediately after pushing to TFT GRAM so idle camera orbs hold 0 bytes of RAM
            orb->imgData.reset();
            orb->imgDisplayed = true;
        } else if (hasFsImage) {
            m_manager.drawFsJpg(orb->imgX, orb->imgY, effectiveImgFile.c_str(), orb->imgScale, orb->imgColor);
        } else if (keepDisplayedRamImage) {
            // Fell through from partial redraw after fillScreen wiped the previous snapshot; re-fetch
            orb->imgDisplayed = false;
            hasImage = false;
            effectiveImgFile = "";
            if (!orb->imgFetchInFlight) {
                queueImageFetch(*orb);
            }
        }
    }
    if (orb->dial.enabled) {
        drawDialOverlay(*orb);
    } else if (arcSweep >= 0) {
        drawArcOverlay(*orb, arcSweep);
    }
    if (orb->iconType != OrbIconType::None) {
        drawIconOverlay(*orb);
    }
    // Keep current TTF loaded when possible to halve FreeType teardown/reinit churn across consecutive DSEG7 orbs
    bool drawValFirst = (!fullVal.isEmpty() && orb->valueFont != DEFAULT_FONT && m_manager.getFont() == orb->valueFont);
    if (drawValFirst) {
        m_manager.setFont(orb->valueFont);
        m_manager.setFontColor(orb->orbTextColor, orb->orbBgColor);
        m_manager.drawString(fullVal, orb->xposval, orb->yposval, static_cast<unsigned int>(valSize), Align::MiddleCenter);
    }
    if (!orb->orbdesc.isEmpty()) {
        m_manager.setFont(DEFAULT_FONT);
        m_manager.setFontColor(orb->orbDescColor, orb->orbBgColor);
        m_manager.drawString(orb->orbdesc, orb->xpostxt, orb->ypostxt, static_cast<unsigned int>(descSize), Align::MiddleCenter);
    }
    if (graphActive) {
        drawGraphBand(*orb, graphPts);
    } else if (!effectiveSub.isEmpty()) {
        m_manager.setFont(DEFAULT_FONT);
        m_manager.setFontColor(orb->orbSubColor, orb->orbBgColor);
        m_manager.drawString(effectiveSub, orb->xpossub, orb->ypossub, static_cast<unsigned int>(subSize), Align::MiddleCenter);
    }
    if (!drawValFirst && !fullVal.isEmpty()) {
        m_manager.setFont(orb->valueFont);
        m_manager.setFontColor(orb->orbTextColor, orb->orbBgColor);
        m_manager.drawString(fullVal, orb->xposval, orb->yposval, static_cast<unsigned int>(valSize), Align::MiddleCenter);
    }
    if (orb->pageCount >= 2) {
        drawPageDots(*orb);
    }

    prev.valid = true;
    prev.bgColor = orb->orbBgColor;
    prev.descColor = orb->orbDescColor;
    prev.textColor = orb->orbTextColor;
    prev.subColor = orb->orbSubColor;
    prev.xpostxt = orb->xpostxt;
    prev.ypostxt = orb->ypostxt;
    prev.xposval = orb->xposval;
    prev.yposval = orb->yposval;
    prev.xpossub = orb->xpossub;
    prev.ypossub = orb->ypossub;
    prev.descSize = descSize;
    prev.valSize = valSize;
    prev.subSize = subSize;
    prev.valueFont = orb->valueFont;
    prev.desc = orb->orbdesc;
    prev.valueWithUnit = fullVal;
    prev.sub = effectiveSub;
    prev.iconType = orb->iconType;
    prev.iconColor = effIconColor;
    prev.pageIndex = orb->pageIndex;
    prev.pageCount = orb->pageCount;
    prev.arcSweep = arcSweep;
    prev.arcColor = effArcColor;
    prev.arcBgColor = orb->arcBgColor;
    prev.dial = orb->dial;
    prev.graphType = orb->graphType;
    prev.graphColor = effGraphColor;
    prev.graphRefColor = orb->graphRefColor;
    prev.hasGraphMin = orb->hasGraphMin;
    prev.hasGraphMax = orb->hasGraphMax;
    prev.hasGraphRefLo = orb->hasGraphRefLo;
    prev.hasGraphRefHi = orb->hasGraphRefHi;
    prev.graphMin = orb->graphMin;
    prev.graphMax = orb->graphMax;
    prev.graphRefLo = orb->graphRefLo;
    prev.graphRefHi = orb->graphRefHi;
    prev.graphPoints = graphPts;
    prev.hasImage = hasImage;
    prev.imgFile = effectiveImgFile;
    prev.imgX = orb->imgX;
    prev.imgY = orb->imgY;
    prev.imgScale = orb->imgScale;
    prev.imgColor = orb->imgColor;
    prev.imgRevision = orb->imgRevision;
}

String MQTTWidget::getName() {
    return "MQTTWidget";
}

const char *const buttonNames[] = {"invalid", "left", "middle", "right"};
#define NAME_SIZE ((sizeof(buttonNames) / sizeof(buttonNames[0])) - 1)
const char *const buttonStates[] = {"nothing", "short", "medium", "long"};
#define STATE_SIZE ((sizeof(buttonStates) / sizeof(buttonStates[0])) - 1)

void MQTTWidget::buttonPressed(uint8_t buttonId, ButtonState state) {
    if (!buttonTopic.isEmpty()) {
        if (!mqttClient.connected()) {
            Log.infoln("MQTT disconnected on button press; reconnecting immediately...");
            lastReconnectAttempt = 0;
            reconnect();
        }
        if (!mqttClient.connected()) {
            Log.warningln("Skipping button publish: MQTT reconnect failed");
            return;
        }
        const char *btnName = buttonNames[buttonId > NAME_SIZE ? 0 : buttonId];
        const char *btnState = buttonStates[state > STATE_SIZE ? 0 : state];
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "{\"button\":\"%s\",\"state\":\"%s\"}", btnName, btnState);
        if (!mqttClient.publish(buttonTopic.c_str(), buffer, false)) {
            Log.warningln("MQTT button publish failed (state=%d), reconnecting and retrying...", mqttClient.state());
            mqttClient.disconnect();
            lastReconnectAttempt = 0;
            reconnect();
            if (!mqttClient.connected() || !mqttClient.publish(buttonTopic.c_str(), buffer, false)) {
                Log.warningln("MQTT button publish retry failed (state=%d)", mqttClient.state());
            }
        }
    } else {
        if (buttonId == BUTTON_OK && state == BTN_SHORT) {
            changeMode();
        }
    }
}

const char *MQTTWidget::getButtonLabel(uint8_t buttonId, ButtonState state) const {
    if (!buttonTopic.isEmpty()) {
        if (!m_buttonLabels.empty()) {
            const char *btnName = buttonNames[buttonId > NAME_SIZE ? 0 : buttonId];
            const char *btnState = buttonStates[state > STATE_SIZE ? 0 : state];
            String key = String(btnName) + "." + btnState;
            auto it = m_buttonLabels.find(key);
            return (it != m_buttonLabels.end()) ? it->second.c_str() : nullptr;
        }
        if (buttonId == BUTTON_OK && state == BTN_SHORT) {
            return "MQTT Action";
        }
        return nullptr;
    }
    if (buttonId == BUTTON_OK && state == BTN_SHORT) {
        return "Redraw";
    }
    return nullptr;
}
