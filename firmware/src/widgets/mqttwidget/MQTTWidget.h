#ifndef MQTT_WIDGET_H
#define MQTT_WIDGET_H

#include "Utils.h"
#include "Widget.h"
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <vector>

enum class OrbGraphType : uint8_t {
    None = 0,
    Line = 1,
    Bar = 2
};

enum class OrbIconType : uint8_t {
    None = 0,
    Garage,
    GarageOpen,
    Flame,
    Printer,
    Temp,
    Drop,
    Air,
    Shield,
    Sun,
    Moon,
    Tv,
    Server,
    Battery,
    Lock,
    Unlock,
    Alert
};

struct OrbDialConfig {
    bool enabled = false;
    float minVal = 0.0f;
    float maxVal = 100.0f;
    float loVal = 25.0f;
    float hiVal = 75.0f;
    float val = 50.0f;
    uint16_t colLo = TFT_BLUE;
    uint16_t colOk = TFT_DARKGREEN;
    uint16_t colHi = TFT_RED;

    bool equals(const OrbDialConfig &other) const;
};

// Structure to hold individual orb configurations
struct OrbConfig {
    int orbid = -1; // Orb identifier
    String orbdesc; // Orb description/title
    uint16_t orbBgColor = TFT_BLACK; // Background color of the orb
    uint16_t orbTextColor = TFT_WHITE; // Main value text color within the orb
    uint16_t orbDescColor = TFT_WHITE; // Label/description text color
    uint16_t orbSubColor = TFT_WHITE; // Subtitle text color
    String topicSrc; // MQTT topic source for data
    int xpostxt = 120; // x axis label
    int ypostxt = 88; // y axis label
    int xposval = 120; // x axis value
    int yposval = 145; // y axis value
    int xpossub = 120; // x axis subtitle
    int ypossub = 185; // y axis subtitle
    String orbvalunit; // value unit
    int orbsize = 24; // main value font size
    int orbDescSize = 24; // description/label font size
    int orbSubSize = 18; // subtitle font size
    TTF_Font valueFont = DEFAULT_FONT; // font for main value
    String jsonField; // JSON field to extract
    String currentValue; // Latest rendered value for this orb
    String currentSub; // Latest rendered optional 3rd-line subtitle
    // Optional built-in vector icon
    OrbIconType iconType = OrbIconType::None;
    uint16_t iconColor = TFT_WHITE;
    bool hasCustomIconColor = false;
    // Optional page indicator dots (drawn at bottom of orb)
    int pageIndex = -1;
    int pageCount = 0;
    // Optional outer rim gauge arc (0..100; < 0 disables)
    float arcPercent = -1.0f;
    uint16_t arcColor = TFT_GREEN;
    uint16_t arcBgColor = 0x2945; // subtle dark grey track
    bool hasCustomArcColor = false;
    // Optional zoned analog dial gauge (takes precedence over arc when enabled)
    OrbDialConfig dial;
    // Optional lower-orb sparkline / bar graph
    OrbGraphType graphType = OrbGraphType::None;
    uint16_t graphColor = TFT_CYAN;
    uint16_t graphRefColor = TFT_DARKGREY;
    bool hasCustomGraphColor = false;
    bool hasGraphMin = false;
    bool hasGraphMax = false;
    bool hasGraphRefLo = false;
    bool hasGraphRefHi = false;
    float graphMin = 0.0f;
    float graphMax = 100.0f;
    float graphRefLo = 0.0f;
    float graphRefHi = 0.0f;
    bool hasExplicitPoints = false;
    std::vector<float> graphPoints;
    // Optional LittleFS image or live HTTP JPEG snapshot (decoded directly from RAM)
    String imgPath; // LittleFS path (e.g. "/icon.jpg")
    String imgUrl; // Remote HTTP/HTTPS JPEG URL (fetched async into RAM)
    String imgAuth; // Optional Authorization header for imgUrl
    int imgX = 0;
    int imgY = 0;
    uint8_t imgScale = 1; // 1, 2, 4, or 8
    uint32_t imgColor = 0; // 0 = original color
    unsigned long imgRefreshSec = 0; // Auto-refresh period in seconds (0 = fetch once per URL)
    unsigned long lastImgFetchMs = 0;
    bool imgFetchInFlight = false;
    bool imgDisplayed = false;
    uint32_t imgRevision = 0;
    std::shared_ptr<std::atomic<uint32_t>> imgGen = std::make_shared<std::atomic<uint32_t>>(0);
    std::shared_ptr<std::vector<uint8_t>> imgData;
    bool hasValue = false; // Whether an initial or live value has been received
    bool dirty = false;
};

// Snapshot of what is physically drawn on each screen to enable flicker-free updates
struct DrawnOrbState {
    bool valid = false;
    uint16_t bgColor = TFT_BLACK;
    uint16_t descColor = TFT_WHITE;
    uint16_t textColor = TFT_WHITE;
    uint16_t subColor = TFT_WHITE;
    int xpostxt = 0;
    int ypostxt = 0;
    int xposval = 0;
    int yposval = 0;
    int xpossub = 0;
    int ypossub = 0;
    int descSize = 0;
    int valSize = 0;
    int subSize = 0;
    TTF_Font valueFont = DEFAULT_FONT;
    String desc;
    String valueWithUnit;
    String sub;
    OrbIconType iconType = OrbIconType::None;
    uint16_t iconColor = TFT_WHITE;
    int pageIndex = -1;
    int pageCount = 0;
    int arcSweep = -1; // -1 = no arc; 0..360 = drawn arc sweep
    uint16_t arcColor = TFT_BLACK;
    uint16_t arcBgColor = TFT_BLACK;
    OrbDialConfig dial;
    OrbGraphType graphType = OrbGraphType::None;
    uint16_t graphColor = TFT_BLACK;
    uint16_t graphRefColor = TFT_BLACK;
    bool hasGraphMin = false;
    bool hasGraphMax = false;
    bool hasGraphRefLo = false;
    bool hasGraphRefHi = false;
    float graphMin = 0.0f;
    float graphMax = 0.0f;
    float graphRefLo = 0.0f;
    float graphRefHi = 0.0f;
    std::vector<float> graphPoints;
    bool hasImage = false;
    String imgFile;
    int imgX = 0;
    int imgY = 0;
    uint8_t imgScale = 1;
    uint32_t imgColor = 0;
    uint32_t imgRevision = 0;
};

struct AutoHistorySeries {
    std::vector<float> points;
    unsigned long lastSampleMs = 0;
};

class MQTTWidget : public Widget {
public:
    /**
     * @brief Constructor for MQTTWidget.
     *
     * @param manager Reference to the ScreenManager.
     */
    MQTTWidget(ScreenManager &manager, ConfigManager &config);
    ~MQTTWidget() override;

    /**
     * @brief Initializes the MQTT connection and subscribes to the setup topic.
     */
    void setup() override;

    /**
     * @brief Handles MQTT loop to process incoming messages.
     *
     * @param force Force update flag.
     */
    void update(bool force = false) override;

    /**
     * @brief Draws all orbs on the display based on current data.
     *
     * @param force Force redraw flag.
     */
    void draw(bool force = false) override;

    /**
     * @brief Handles mode changes (if applicable).
     */
    void changeMode();

    void buttonPressed(uint8_t buttonId, ButtonState state) override;
    const char *getButtonLabel(uint8_t buttonId, ButtonState state) const override;
    String getName() override;

private:
    // MQTT-related members
    std::string mqttHost{""}; // MQTT broker host
    int mqttPort{1883}; // MQTT broker port
    unsigned long lastReconnectAttempt{0}; // Last reconnection attempt time
    WiFiClient wifiClient; // Wi-Fi client for MQTT
    PubSubClient mqttClient; // MQTT client
    std::string mqttSetupTopic{""}; // MQTT setup topic
    std::string mqttUser{""}; // MQTT user (empty if authentication is not required)
    std::string mqttPass{""}; // MQTT pass (empty if authentication is not required)

    // Configuration from setup topic
    std::vector<OrbConfig> orbConfigs; // Vector of orb configurations

    // Topic for button press & optional custom button labels from setup JSON
    String buttonTopic;
    std::map<String, String> m_buttonLabels;
    bool m_everDrawn = false;
    unsigned long m_setupDrawDeadline = 0;
    DrawnOrbState m_drawnState[NUM_SCREENS];
    std::map<String, AutoHistorySeries> m_autoHistory;

    // Static callback proxy
    static void staticCallback(char *topic, byte *payload, unsigned int length);

    // Static instance pointer
    static MQTTWidget *instance;

    // Helper functions
    void reconnect(); // Handle MQTT reconnection
    void callback(char *topic, byte *payload, unsigned int length); // MQTT message callback
    void handleSetupMessage(const String &message); // Process setup JSON
    void subscribeToOrbs(); // Subscribe to all configured orb topics (deduplicated)
    void syncSubscriptions(const std::set<String> &oldTopics); // Diff-update subscriptions
    uint16_t getColorFromString(const String &colorStr); // Convert color string to uint16_t
    OrbGraphType getGraphTypeFromString(const String &graphStr) const;
    OrbIconType getIconTypeFromString(const String &iconStr) const;
    TTF_Font getFontFromString(const String &fontStr) const;
    uint8_t sanitizeJpgScale(int rawScale) const;
    void queueImageFetch(OrbConfig &orb);
    bool applyDialJson(OrbConfig &orb, JsonVariant dialVariant);
    String variantToString(JsonVariant value) const; // Convert JSON scalar to String
    void recordAutoHistory(OrbConfig &orb);
    const std::vector<float> &getEffectiveGraphPoints(const OrbConfig &orb) const;
    void clearRimRing(uint16_t bgColor);
    void drawArcOverlay(const OrbConfig &orb, int arcSweep);
    void drawDialOverlay(const OrbConfig &orb);
    void drawIconOverlay(const OrbConfig &orb);
    void drawPageDots(const OrbConfig &orb);
    void drawGraphBand(const OrbConfig &orb, const std::vector<float> &points);
    void invalidateDrawnState(); // Force full redraw on next draw
    void drawOrb(int orbid, bool forceFull = false); // Draw a single orb based on orbid

    WidgetTimer &m_drawTimer;
    WidgetTimer &m_updateTimer;

#ifndef MQTT_UPDATE_DELAY
    #define MQTT_UPDATE_DELAY TimeFrequency::Immediate
#endif

#ifndef MQTT_DRAW_DELAY
    #define MQTT_DRAW_DELAY TimeFrequency::TenSeconds
#endif
};

#endif // MQTT_WIDGET_H
