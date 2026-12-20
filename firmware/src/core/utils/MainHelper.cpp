#include "MainHelper.h"
#include "GlobalResources.h"
#include "LittleFSHelper.h"
#include "LogBuffer.h"
#include "Translations.h"
#include "config_helper.h"
#include "icons.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>
#include <GlobalTime.h>
#include <HTTPClient.h>
#include <TaskManager.h>
#include <TimeLib.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <esp_debug_helpers.h>
#include <esp_freertos_hooks.h>
#include <esp_ota_ops.h>
#include <esp_private/panic_internal.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <nvs_flash.h>
#include <vector>
#include <xtensa/xtensa_context.h>

namespace {
    bool isSafeLittleFsPath(const String &path) {
        return path.startsWith("/") && path.indexOf("..") == -1 && path.indexOf('\\') == -1;
    }

    String normalizeDir(String dir) {
        if (dir.isEmpty()) {
            return "/";
        }
        if (!dir.startsWith("/")) {
            dir = "/" + dir;
        }
        while (dir.indexOf("//") != -1) {
            dir.replace("//", "/");
        }
        if (!dir.endsWith("/")) {
            dir += "/";
        }
        return dir;
    }

    String stripTrailingSlash(String dir) {
        while (dir.length() > 1 && dir.endsWith("/")) {
            dir.remove(dir.length() - 1);
        }
        return dir;
    }

    String escapeHtml(const String &input) {
        String out;
        out.reserve(input.length());
        for (size_t i = 0; i < input.length(); i++) {
            char c = input.charAt(i);
            switch (c) {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            case '\'':
                out += "&#39;";
                break;
            default:
                out += c;
                break;
            }
        }
        return out;
    }

    const char *resetReasonToString(esp_reset_reason_t reason) {
        switch (reason) {
        case ESP_RST_POWERON:
            return "POWERON";
        case ESP_RST_EXT:
            return "EXTERNAL";
        case ESP_RST_SW:
            return "SOFTWARE";
        case ESP_RST_PANIC:
            return "PANIC";
        case ESP_RST_INT_WDT:
            return "INT_WDT";
        case ESP_RST_TASK_WDT:
            return "TASK_WDT";
        case ESP_RST_WDT:
            return "WDT";
        case ESP_RST_DEEPSLEEP:
            return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:
            return "BROWNOUT";
        case ESP_RST_SDIO:
            return "SDIO";
        default:
            return "UNKNOWN";
        }
    }

    std::string formatHourMinute(int hour, int minute) {
        char buf[6];
        snprintf(buf, sizeof(buf), "%02d:%02d", constrain(hour, 0, 23), constrain(minute, 0, 59));
        return std::string(buf);
    }

    int parseTimeToMinutes(const std::string &hhmm, int fallbackHour) {
        int h = fallbackHour;
        int m = 0;
        if (sscanf(hhmm.c_str(), "%d:%d", &h, &m) >= 1) {
            if (h >= 0 && h <= 23 && m >= 0 && m <= 59) {
                return h * 60 + m;
            }
        }
        return constrain(fallbackHour, 0, 23) * 60;
    }
} // namespace

static Button buttonLeft;
static Button buttonMiddle;
static Button buttonRight;
static WiFiManager *s_wifiManager = nullptr;
static ConfigManager *s_configManager = nullptr;
static ScreenManager *s_screenManager = nullptr;
static WidgetSet *s_widgetSet = nullptr;
static bool s_widgetAutoCycle = (WIDGET_CYCLE_DELAY > 0);
static int s_widgetCycleDelay = (WIDGET_CYCLE_DELAY > 0) ? WIDGET_CYCLE_DELAY : 60;
static int s_startupWidget = DEFAULT_STARTUP_WIDGET;
static unsigned long s_widgetCycleDelayPrev = 0;
static bool s_widgetLocked = false;
static int s_orbRotation = ORB_ROTATION;
static std::string s_timezoneLocation = TIMEZONE_API_LOCATION;
static std::string s_ntpServer = NTP_SERVER;
static std::string s_deviceHostname = DEVICE_HOSTNAME;
static bool s_portalAuth = WEBPORTAL_AUTH_ENABLED || (WEBPORTAL_PASSWORD[0] != '\0');
static std::string s_portalUser = WEBPORTAL_USER;
static std::string s_portalPass = WEBPORTAL_PASSWORD;
static std::string s_portalApiKey = WEBPORTAL_API_KEY;
static int s_bootMode = BOOT_SCREEN_MODE;
static int s_bootDuration = BOOT_SCREEN_DURATION;
static bool s_bootShowStatus = BOOT_SHOW_STATUS;
static std::string s_welcomeText = WELCOME_TEXT;
static bool s_customSplashActive = false;
static unsigned long s_welcomeStartMs = 0;

static bool isPortalAuthActive() {
    return s_portalAuth && !s_portalPass.empty();
}
static int s_tftBrightness = TFT_BRIGHTNESS;
static bool s_nightMode = DIM_ENABLED;
static int s_nightSchedule = DIM_SUN_SYNC; // 0 = Fixed Hours, 1 = Sunrise / Sunset
static int s_nightSunOffset = DIM_SUN_OFFSET;
static std::string s_nightLat = NIGHT_LATITUDE;
static std::string s_nightLon = NIGHT_LONGITUDE;
static time_t s_sunRiseUtc = 0;
static time_t s_sunSetUtc = 0;
static void resolveNightWindow(int &outStartMin, int &outEndMin, int &outSunriseMin, int &outSunsetMin, const char *&outSource);
static bool s_nightPauseCycle = false;
static bool s_isInNightMode = false;
static int s_nightWidget = DEFAULT_NIGHT_WIDGET;
static int s_preNightWidgetIndex = -1;
static bool s_hudActive = false;
static bool s_hudBrightEdit = false;
static bool s_hudBrightSaved = false;
static unsigned long s_hudBrightSavedMs = 0;
static bool s_hudRebootConfirm = false;
static bool s_hudInfoView = false;
static uint8_t s_hudInfoPage = 0;
static uint8_t s_hudIndex = 0;
static unsigned long s_hudLastActivityMs = 0;
static bool s_displaySleeping = false;
static constexpr unsigned long HUD_TIMEOUT_MS = 15000UL;
static std::string s_dimStartTime;
static std::string s_dimEndTime;
static int s_dimBrightness = DIM_BRIGHTNESS;
static int s_languageId = LANGUAGE;

struct CoreLoadTracker {
    volatile bool inIdle = false;
    volatile int64_t idleEnterUs = 0;
    volatile int64_t lastIdleUs = 0;
    volatile uint32_t idleUs = 0;
    volatile int64_t windowStartUs = 0;
    volatile uint8_t lastPct = 0;
};

static constexpr const char *kRebootHistoryPath = "/reboot_history.json";
static constexpr size_t MAX_REBOOT_HISTORY = 10;
static constexpr uint32_t RTC_TELEM_MAGIC = 0x494F5242UL; // "IORB"
static constexpr uint32_t RTC_PANIC_MAGIC = 0x50414E43UL; // "PANC"
static constexpr size_t MAX_PANIC_BT = 12;

struct RtcBootTelemetry {
    uint32_t magic;
    uint32_t uptimeSec;
    uint32_t freeHeap;
    uint32_t minFreeHeap;
    uint32_t largestBlock;
    int64_t lastEpoch;
    char activeWidget[24];
    char lastOp0[20];
    char lastOp1[20];
    uint32_t checksum;
};

struct RtcPanicRecord {
    uint32_t magic;
    int32_t core;
    uint32_t exccause;
    uint32_t excvaddr;
    uint32_t pc;
    uint32_t btCount;
    uint32_t bt[MAX_PANIC_BT];
    char reason[28];
    uint32_t checksum;
};

RTC_NOINIT_ATTR static RtcBootTelemetry s_rtcTelemetry;
RTC_NOINIT_ATTR static RtcPanicRecord s_rtcPanic;
static unsigned long s_lastTelemetryUpdateMs = 0;
static String s_rebootHistoryCache = "[]";
static bool s_rebootHistoryEnabled = true;

static uint32_t IRAM_ATTR computePanicChecksum(const RtcPanicRecord &p) {
    const uint8_t *raw = reinterpret_cast<const uint8_t *>(&p);
    const size_t len = offsetof(RtcPanicRecord, checksum);
    uint32_t h = 2166136261UL;
    for (size_t i = 0; i < len; i++) {
        h ^= raw[i];
        h *= 16777619UL;
    }
    return h;
}

static String getElfSha16() {
    const esp_app_desc_t *desc = esp_ota_get_app_description();
    if (!desc) {
        return "";
    }
    char buf[17] = {};
    for (int i = 0; i < 8; i++) {
        snprintf(buf + i * 2, 3, "%02x", desc->app_elf_sha256[i]);
    }
    return String(buf);
}

static bool isRtcPanicValid() {
    return s_rtcPanic.magic == RTC_PANIC_MAGIC &&
           s_rtcPanic.checksum == computePanicChecksum(s_rtcPanic);
}

extern "C" void __real_esp_panic_handler(panic_info_t *info);

extern "C" void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t *info) {
    if (info != nullptr) {
        s_rtcPanic.magic = RTC_PANIC_MAGIC;
        s_rtcPanic.core = info->core;
        s_rtcPanic.pc = reinterpret_cast<uint32_t>(info->addr);
        s_rtcPanic.exccause = 0;
        s_rtcPanic.excvaddr = 0;
        s_rtcPanic.btCount = 0;
        for (size_t i = 0; i < MAX_PANIC_BT; i++) {
            s_rtcPanic.bt[i] = 0;
        }
        for (size_t i = 0; i < sizeof(s_rtcPanic.reason); i++) {
            s_rtcPanic.reason[i] = '\0';
        }
        // Copy exception reason safely without calling flash-resident libc functions
        if (info->reason != nullptr) {
            const uint32_t rAddr = reinterpret_cast<uint32_t>(info->reason);
            if (rAddr >= 0x3F400000UL && rAddr < 0x400C0000UL) {
                for (size_t i = 0; i + 1 < sizeof(s_rtcPanic.reason); i++) {
                    char c = info->reason[i];
                    s_rtcPanic.reason[i] = c;
                    if (c == '\0') {
                        break;
                    }
                }
            }
        }
        if (info->frame != nullptr) {
            const XtExcFrame *exc = reinterpret_cast<const XtExcFrame *>(info->frame);
            s_rtcPanic.pc = static_cast<uint32_t>(exc->pc);
            s_rtcPanic.exccause = static_cast<uint32_t>(exc->exccause);
            s_rtcPanic.excvaddr = static_cast<uint32_t>(exc->excvaddr);

            esp_backtrace_frame_t stk = {
                .pc = static_cast<uint32_t>(exc->pc),
                .sp = static_cast<uint32_t>(exc->a1),
                .next_pc = static_cast<uint32_t>(exc->a0),
                .exc_frame = exc,
            };
            s_rtcPanic.bt[0] = esp_cpu_process_stack_pc(stk.pc);
            s_rtcPanic.btCount = 1;
            for (size_t i = 1; i < MAX_PANIC_BT && stk.next_pc != 0; i++) {
                if (!esp_backtrace_get_next_frame(&stk)) {
                    break;
                }
                s_rtcPanic.bt[s_rtcPanic.btCount++] = esp_cpu_process_stack_pc(stk.pc);
            }
        }
        s_rtcPanic.checksum = computePanicChecksum(s_rtcPanic);
    }
    __real_esp_panic_handler(info);
}

static uint32_t computeRtcChecksum(const RtcBootTelemetry &t) {
    const uint8_t *p = reinterpret_cast<const uint8_t *>(&t);
    const size_t len = offsetof(RtcBootTelemetry, checksum);
    uint32_t h = 2166136261UL;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 16777619UL;
    }
    return h;
}

static bool isRtcTelemetryValid() {
    return s_rtcTelemetry.magic == RTC_TELEM_MAGIC &&
           s_rtcTelemetry.checksum == computeRtcChecksum(s_rtcTelemetry);
}

static void recordBootHistory() {
    s_rebootHistoryEnabled = s_configManager ? s_configManager->getConfigBool("rebootHist", true) : true;
    if (!s_rebootHistoryEnabled) {
        if (LittleFS.exists(kRebootHistoryPath)) {
            File rf = LittleFS.open(kRebootHistoryPath, "r");
            if (rf) {
                s_rebootHistoryCache = rf.readString();
                rf.close();
            }
        }
        return;
    }

    JsonDocument oldDoc;
    if (LittleFS.exists(kRebootHistoryPath)) {
        File rf = LittleFS.open(kRebootHistoryPath, "r");
        if (rf) {
            deserializeJson(oldDoc, rf);
            rf.close();
        }
    }

    uint32_t nextBootNum = 1;
    if (oldDoc.is<JsonArray>() && oldDoc.size() > 0) {
        nextBootNum = oldDoc[0]["boot"].as<uint32_t>() + 1;
    }

    JsonDocument newDoc;
    JsonArray arr = newDoc.to<JsonArray>();
    JsonObject entry = arr.add<JsonObject>();
    entry["boot"] = nextBootNum;
    entry["reason"] = resetReasonToString(esp_reset_reason());
    entry["elf_sha"] = getElfSha16();

    if (isRtcTelemetryValid()) {
        entry["prev_uptime_s"] = s_rtcTelemetry.uptimeSec;
        entry["prev_widget"] = s_rtcTelemetry.activeWidget[0] ? s_rtcTelemetry.activeWidget : "Unknown";
        entry["prev_free_heap"] = s_rtcTelemetry.freeHeap;
        entry["prev_min_heap"] = s_rtcTelemetry.minFreeHeap;
        entry["prev_max_blk"] = s_rtcTelemetry.largestBlock;
        if (s_rtcTelemetry.lastOp0[0] || s_rtcTelemetry.lastOp1[0]) {
            String opStr = String("C0:") + (s_rtcTelemetry.lastOp0[0] ? s_rtcTelemetry.lastOp0 : "-") +
                           " C1:" + (s_rtcTelemetry.lastOp1[0] ? s_rtcTelemetry.lastOp1 : "-");
            entry["prev_op"] = opStr;
        }
        if (s_rtcTelemetry.lastEpoch > 0) {
            entry["prev_epoch"] = static_cast<long>(s_rtcTelemetry.lastEpoch);
        }
    }

    if (isRtcPanicValid()) {
        entry["panic_core"] = s_rtcPanic.core;
        if (s_rtcPanic.reason[0] != '\0') {
            entry["panic_reason"] = s_rtcPanic.reason;
        }
        entry["panic_cause"] = s_rtcPanic.exccause;
        char hexBuf[16];
        snprintf(hexBuf, sizeof(hexBuf), "0x%08lx", static_cast<unsigned long>(s_rtcPanic.pc));
        entry["panic_pc"] = hexBuf;
        snprintf(hexBuf, sizeof(hexBuf), "0x%08lx", static_cast<unsigned long>(s_rtcPanic.excvaddr));
        entry["panic_vaddr"] = hexBuf;
        if (s_rtcPanic.btCount > 0) {
            String btStr;
            size_t cnt = min<size_t>(s_rtcPanic.btCount, MAX_PANIC_BT);
            for (size_t i = 0; i < cnt; i++) {
                if (i > 0) {
                    btStr += " ";
                }
                snprintf(hexBuf, sizeof(hexBuf), "0x%08lx", static_cast<unsigned long>(s_rtcPanic.bt[i]));
                btStr += hexBuf;
            }
            entry["panic_bt"] = btStr;
        }
        s_rtcPanic.magic = 0;
    }

    if (oldDoc.is<JsonArray>()) {
        for (JsonVariant v : oldDoc.as<JsonArray>()) {
            if (arr.size() >= MAX_REBOOT_HISTORY) {
                break;
            }
            arr.add(v);
        }
    }

    s_rebootHistoryCache = "";
    serializeJson(newDoc, s_rebootHistoryCache);
    File wf = LittleFS.open(kRebootHistoryPath, "w");
    if (wf) {
        wf.print(s_rebootHistoryCache);
        wf.close();
    }

    // Initialize clean RTC snapshot for the new boot session (0 flash writes during uptime)
    memset(&s_rtcTelemetry, 0, sizeof(s_rtcTelemetry));
    s_rtcTelemetry.magic = RTC_TELEM_MAGIC;
    s_rtcTelemetry.freeHeap = Utils::getDramFree();
    s_rtcTelemetry.minFreeHeap = Utils::getDramMinFree();
    s_rtcTelemetry.largestBlock = Utils::getDramMaxBlock();
    strncpy(s_rtcTelemetry.activeWidget, "Booting", sizeof(s_rtcTelemetry.activeWidget) - 1);
    s_rtcTelemetry.checksum = computeRtcChecksum(s_rtcTelemetry);
}

static void clearWelcomeTextSlot(int orbIdx) {
    if (orbIdx < 0 || orbIdx >= NUM_SCREENS) {
        return;
    }
    String parts[NUM_SCREENS];
    String raw(s_welcomeText.c_str());
    int start = 0;
    for (int i = 0; i < NUM_SCREENS && start <= static_cast<int>(raw.length()); i++) {
        int sep = raw.indexOf('|', start);
        parts[i] = (sep == -1) ? raw.substring(start) : raw.substring(start, sep);
        parts[i].trim();
        if (sep == -1) {
            break;
        }
        start = sep + 1;
    }
    if (parts[orbIdx].isEmpty()) {
        return;
    }
    parts[orbIdx] = "";
    int lastNonEmpty = -1;
    for (int i = 0; i < NUM_SCREENS; i++) {
        if (!parts[i].isEmpty()) {
            lastNonEmpty = i;
        }
    }
    String rebuilt;
    for (int i = 0; i <= lastNonEmpty; i++) {
        if (i > 0) {
            rebuilt += "|";
        }
        rebuilt += parts[i];
    }
    s_welcomeText = rebuilt.c_str();
    if (s_configManager) {
        s_configManager->putConfigString("welcomeText", s_welcomeText.c_str());
    }
}

static CoreLoadTracker s_coreLoad[2];

static bool IRAM_ATTR cpuIdleHook(int core) {
    CoreLoadTracker &t = s_coreLoad[core];
    int64_t now = esp_timer_get_time();
    t.lastIdleUs = now;
    if (!t.inIdle) {
        t.idleEnterUs = now;
        t.inIdle = true;
    }
    return true;
}

static void IRAM_ATTR cpuTickHook(int core) {
    CoreLoadTracker &t = s_coreLoad[core];
    int64_t now = esp_timer_get_time();
    if (t.windowStartUs == 0) {
        t.windowStartUs = now;
        t.inIdle = false;
        return;
    }
    if (t.inIdle) {
        int64_t dt = now - t.idleEnterUs;
        if (dt > 0 && dt <= 1050) {
            t.idleUs += static_cast<uint32_t>(dt);
        }
        t.inIdle = false;
    }
    int64_t elapsed = now - t.windowStartUs;
    if (elapsed >= 1000000LL) {
        uint32_t win = (elapsed > 10000000LL) ? 10000000U : static_cast<uint32_t>(elapsed);
        uint32_t idle = (t.idleUs > win) ? win : t.idleUs;
        uint32_t busy = win - idle;
        uint32_t pct = (busy * 100U) / win;
        t.lastPct = (pct > 100U) ? 100 : static_cast<uint8_t>(pct);
        t.idleUs = 0;
        t.windowStartUs = now;
    }
}

static bool IRAM_ATTR idleHookCore0() {
    return cpuIdleHook(0);
}

static bool IRAM_ATTR idleHookCore1() {
    return cpuIdleHook(1);
}

static void IRAM_ATTR tickHookCore0() {
    cpuTickHook(0);
}

static void IRAM_ATTR tickHookCore1() {
    cpuTickHook(1);
}

static uint8_t getCoreLoadPct(int core) {
    if (core < 0 || core > 1) {
        return 0;
    }
    const CoreLoadTracker &t = s_coreLoad[core];
    if (t.lastIdleUs > 0 && (esp_timer_get_time() - t.lastIdleUs) > 500000LL) {
        return 100;
    }
    return t.lastPct;
}

void MainHelper::init(WiFiManager *wm, ConfigManager *cm, ScreenManager *sm, WidgetSet *ws) {
    s_wifiManager = wm;
    s_configManager = cm;
    s_screenManager = sm;
    s_widgetSet = ws;
    esp_register_freertos_idle_hook_for_cpu(idleHookCore0, 0);
    esp_register_freertos_idle_hook_for_cpu(idleHookCore1, 1);
    esp_register_freertos_tick_hook_for_cpu(tickHookCore0, 0);
    esp_register_freertos_tick_hook_for_cpu(tickHookCore1, 1);
    watchdogInit();
}

/**
 * The ISR handlers must be static
 */
void IRAM_ATTR MainHelper::isrButtonChangeLeft() { buttonLeft.isrButtonChange(); }
void IRAM_ATTR MainHelper::isrButtonChangeMiddle() { buttonMiddle.isrButtonChange(); }
void IRAM_ATTR MainHelper::isrButtonChangeRight() { buttonRight.isrButtonChange(); }

void MainHelper::setupButtons() {
    bool invertButtons = s_orbRotation == 1 || s_orbRotation == 2;
    int leftPin = BUTTON_LEFT_PIN;
    int middlePin = BUTTON_MIDDLE_PIN;
    int rightPin = BUTTON_RIGHT_PIN;

    if (invertButtons) {
        leftPin = BUTTON_RIGHT_PIN;
        rightPin = BUTTON_LEFT_PIN;
    }

    buttonLeft.begin(leftPin);
    buttonMiddle.begin(middlePin);
    buttonRight.begin(rightPin);

    attachInterrupt(digitalPinToInterrupt(leftPin), isrButtonChangeLeft, CHANGE);
    attachInterrupt(digitalPinToInterrupt(middlePin), isrButtonChangeMiddle, CHANGE);
    attachInterrupt(digitalPinToInterrupt(rightPin), isrButtonChangeRight, CHANGE);
}

void MainHelper::setupConfig() {
    // Set language here to get i18n strings for the configuration
    I18n::setLanguageId(s_configManager->getConfigInt("lang", LANGUAGE));
    s_configManager->addConfigString("General", "timezoneLoc", &s_timezoneLocation, 30, t_timezoneLoc);
    String *optLang = I18n::getAllLanguages();
    s_configManager->addConfigComboBox("General", "lang", &s_languageId, optLang, LANG_NUM, t_language);
    int savedCycleDelay = s_configManager->getConfigInt("widgetCycDelay", WIDGET_CYCLE_DELAY);
    s_widgetAutoCycle = (savedCycleDelay > 0);
    s_configManager->addConfigBool("General", "widgetAutoCyc", &s_widgetAutoCycle, t_widgetAutoCycle);
    s_configManager->addConfigInt("General", "widgetCycDelay", &s_widgetCycleDelay, t_widgetCycleDelay);
    if (s_widgetCycleDelay <= 0) {
        s_widgetCycleDelay = 60;
    }
    s_configManager->setLiveUpdatable("General", "widgetAutoCyc");
    s_configManager->setLiveUpdatable("General", "widgetCycDelay");
    s_configManager->addOnChangeCallback("General", [](const char *, const char *varName) {
        if (strcmp(varName, "widgetAutoCyc") == 0 || strcmp(varName, "widgetCycDelay") == 0) {
            if (s_widgetCycleDelay <= 0) {
                s_widgetCycleDelay = 60;
            }
            s_widgetCycleDelayPrev = millis();
        }
    });
    s_configManager->addConfigString("General", "ntpServer", &s_ntpServer, 30, t_ntpServer, true);
    s_configManager->addConfigString("General", "hostname", &s_deviceHostname, 32, t_deviceHostname, true);
    s_configManager->addConfigBool("General", "rebootHist", &s_rebootHistoryEnabled, t_rebootHistory, true);
    s_configManager->setLiveUpdatable("General", "rebootHist");
    s_configManager->addConfigBool("Auth", "portalAuth", &s_portalAuth, t_portalAuth);
    s_configManager->addConfigString("Auth", "portalUser", &s_portalUser, 32, t_portalUser);
    s_configManager->addConfigString("Auth", "portalPass", &s_portalPass, 32, t_portalPass);
    s_configManager->addConfigString("Auth", "portalApiKey", &s_portalApiKey, 48, t_portalApiKey);
    s_configManager->setLiveUpdatable("Auth", "portalAuth");
    s_configManager->setLiveUpdatable("Auth", "portalUser");
    s_configManager->setLiveUpdatable("Auth", "portalPass");
    s_configManager->setLiveUpdatable("Auth", "portalApiKey");

    // Boot Screen section (per-orb text/images, duration, and status overlay toggle)
    // Auto-migrate legacy custom welcomeText or /splash/ images to Custom mode BEFORE creating the dropdown
    if (s_configManager->getConfigInt("bootMode", -1) == -1) {
        std::string savedWelcome = s_configManager->getConfigString("welcomeText", WELCOME_TEXT);
        bool hasAnyCustom = !savedWelcome.empty();
        for (int i = 0; !hasAnyCustom && i < NUM_SCREENS; i++) {
            if (LittleFS.exists("/splash/" + String(i) + ".jpg")) {
                hasAnyCustom = true;
            }
        }
        if (hasAnyCustom) {
            s_bootMode = 1;
        }
    }
    s_configManager->addConfigComboBox("Boot Screen", "bootMode", &s_bootMode, t_bootModes, t_bootMode);
    s_configManager->addConfigInt("Boot Screen", "bootDuration", &s_bootDuration, t_bootDuration);
    s_configManager->addConfigBool("Boot Screen", "bootShowStatus", &s_bootShowStatus, t_bootShowStatus);
    s_configManager->addConfigString("Boot Screen", "welcomeText", &s_welcomeText, 80, t_welcomeText);
    s_configManager->setLiveUpdatable("Boot Screen", "bootMode");
    s_configManager->setLiveUpdatable("Boot Screen", "bootDuration");
    s_configManager->setLiveUpdatable("Boot Screen", "bootShowStatus");
    s_configManager->setLiveUpdatable("Boot Screen", "welcomeText");
    // Enforce mutual exclusivity: clear any welcomeText slot that already has a /splash/<n>.jpg image
    for (int i = 0; i < NUM_SCREENS; i++) {
        String sp = "/splash/" + String(i) + ".jpg";
        if (LittleFS.exists(sp)) {
            clearWelcomeTextSlot(i);
        }
    }
    s_configManager->addOnChangeCallback("Boot Screen", [](const char *, const char *varName) {
        if (strcmp(varName, "welcomeText") != 0) {
            return;
        }
        String raw(s_welcomeText.c_str());
        int start = 0;
        for (int i = 0; i < NUM_SCREENS && start <= static_cast<int>(raw.length()); i++) {
            int sep = raw.indexOf('|', start);
            String part = (sep == -1) ? raw.substring(start) : raw.substring(start, sep);
            part.trim();
            if (!part.isEmpty()) {
                String sp = "/splash/" + String(i) + ".jpg";
                if (LittleFS.exists(sp)) {
                    LittleFS.remove(sp);
                }
            }
            if (sep == -1) {
                break;
            }
            start = sep + 1;
        }
    });
    s_configManager->addConfigComboBox("TFT Settings", "orbRotation", &s_orbRotation, t_orbRot, t_orbRotation);
    s_configManager->addConfigBool("TFT Settings", "nightmode", &s_nightMode, t_nightmode);
    s_configManager->addConfigComboBox("TFT Settings", "nightSchedule", &s_nightSchedule, t_nightSchedules, t_nightSchedule);
    int legacyStartH = s_configManager->getConfigInt("dimStartHour", DIM_START_HOUR);
    int legacyEndH = s_configManager->getConfigInt("dimEndHour", DIM_END_HOUR);
    s_dimStartTime = formatHourMinute(legacyStartH, 0);
    s_dimEndTime = formatHourMinute(legacyEndH, 0);
    s_configManager->addConfigString("TFT Settings", "dimStartTime", &s_dimStartTime, 5, t_dimStartHour, false);
    s_configManager->addConfigString("TFT Settings", "dimEndTime", &s_dimEndTime, 5, t_dimEndHour, false);
    s_configManager->addConfigInt("TFT Settings", "nightSunOff", &s_nightSunOffset, t_nightSunOffset, false);
    s_configManager->addConfigBool("TFT Settings", "nightPauseCyc", &s_nightPauseCycle, t_nightPauseCycle, true);
    s_configManager->addConfigInt("TFT Settings", "tftBrightness", &s_tftBrightness, t_tftBrightness, true);
    s_configManager->addConfigString("TFT Settings", "nightLat", &s_nightLat, 16, t_nightLat, true);
    s_configManager->addConfigString("TFT Settings", "nightLon", &s_nightLon, 16, t_nightLon, true);
    s_configManager->addConfigInt("TFT Settings", "dimBrightness", &s_dimBrightness, t_dimBrightness, true);

    // Brightness & night-mode settings apply immediately on /param save without rebooting
    s_configManager->setLiveUpdatable("TFT Settings", "nightmode");
    s_configManager->setLiveUpdatable("TFT Settings", "nightSchedule");
    s_configManager->setLiveUpdatable("TFT Settings", "nightPauseCyc");
    s_configManager->setLiveUpdatable("TFT Settings", "tftBrightness");
    s_configManager->setLiveUpdatable("TFT Settings", "dimStartTime");
    s_configManager->setLiveUpdatable("TFT Settings", "dimEndTime");
    s_configManager->setLiveUpdatable("TFT Settings", "nightSunOff");
    s_configManager->setLiveUpdatable("TFT Settings", "nightLat");
    s_configManager->setLiveUpdatable("TFT Settings", "nightLon");
    s_configManager->setLiveUpdatable("TFT Settings", "dimBrightness");

    s_configManager->addOnChangeCallback("TFT Settings", [](const char *, const char *varName) {
        if (strcmp(varName, "orbRotation") == 0) {
            return; // orbRotation still requires restart
        }
        GlobalTime *gt = GlobalTime::getInstance();
        if (gt && gt->getUnixEpoch() > 0) {
            updateBrightnessByTime(gt->getHour24(), gt->getMinute());
            if ((strcmp(varName, "nightWidget") == 0 || strcmp(varName, "nightPauseCyc") == 0) &&
                s_isInNightMode && s_nightPauseCycle && s_nightWidget > 0 && s_widgetSet) {
                uint8_t targetIdx = static_cast<uint8_t>(s_nightWidget - 1);
                if (targetIdx < s_widgetSet->getCount() && s_widgetSet->getCurrentIndex() != targetIdx) {
                    if (s_preNightWidgetIndex < 0) {
                        s_preNightWidgetIndex = s_widgetSet->getCurrentIndex();
                    }
                    s_widgetSet->select(targetIdx);
                }
            }
        } else if (s_screenManager) {
            uint8_t val = static_cast<uint8_t>(constrain(s_tftBrightness, 0, 255));
            if (s_screenManager->setBrightness(val)) {
                s_screenManager->clearAllScreens();
                if (s_widgetSet) {
                    s_widgetSet->drawCurrent(true);
                }
            }
        }
    });
}

void MainHelper::setupStartupWidget() {
    if (!s_widgetSet || !s_configManager) {
        return;
    }
    uint8_t count = s_widgetSet->getCount();
    if (count == 0) {
        return;
    }
    String options[MAX_WIDGETS];
    for (uint8_t i = 0; i < count && i < MAX_WIDGETS; i++) {
        options[i] = s_widgetSet->getNameAt(i);
    }
    s_configManager->addConfigComboBox("General", "startWidget", &s_startupWidget, options, count, t_startupWidget);
    s_configManager->setLiveUpdatable("General", "startWidget");
    if (s_startupWidget < 0 || s_startupWidget >= count) {
        s_startupWidget = 0;
    }
    s_widgetSet->setInitialIndex(static_cast<uint8_t>(s_startupWidget));
    Log.infoln("Startup widget: %s (index %d)", s_widgetSet->getNameAt(static_cast<uint8_t>(s_startupWidget)).c_str(), s_startupWidget);

    String nightOptions[MAX_WIDGETS + 1];
    nightOptions[0] = i18nStr(t_nightWidgetNone);
    for (uint8_t i = 0; i < count && i < MAX_WIDGETS; i++) {
        nightOptions[i + 1] = options[i];
    }
    s_configManager->addConfigComboBox("TFT Settings", "nightWidget", &s_nightWidget, nightOptions, count + 1, t_nightWidget, true);
    s_configManager->setLiveUpdatable("TFT Settings", "nightWidget");
    if (s_nightWidget < 0 || s_nightWidget > count) {
        s_nightWidget = 0;
    }
    if (s_nightWidget > 0) {
        Log.infoln("Night mode widget: %s", s_widgetSet->getNameAt(static_cast<uint8_t>(s_nightWidget - 1)).c_str());
    }
}

namespace {
    void drawHudOrb(int orb, bool selected) {
        if (!s_screenManager) {
            return;
        }
        s_screenManager->selectScreen(orb);
        s_screenManager->fillScreen(TFT_BLACK);

        uint16_t trackCol = s_screenManager->color565(36, 42, 52);
        uint16_t selCol = s_screenManager->color565(31, 163, 236);
        uint16_t mutedCol = s_screenManager->color565(139, 148, 158);
        uint16_t accent = selCol;
        if (orb == 0) {
            accent = s_screenManager->color565(255, 180, 0); // Amber
        } else if (orb == 1) {
            accent = s_widgetLocked ? s_screenManager->color565(255, 146, 43) : s_screenManager->color565(32, 213, 115);
        } else if (orb == 2) {
            accent = s_screenManager->color565(138, 120, 255); // Indigo
        } else if (orb == 3) {
            accent = s_screenManager->color565(56, 184, 245); // Sky
        } else if (orb == 4) {
            accent = s_screenManager->color565(255, 82, 82); // Red
        }

        if (orb == 0 && s_hudBrightEdit) {
            int curPct = static_cast<int>(roundf(s_screenManager->getBrightness() * 100.0f / 255.0f));
            uint32_t sweep = static_cast<uint32_t>(constrain(curPct, 0, 100)) * 360U / 100U;
            s_screenManager->drawSmoothArc(120, 120, 117, 107, 0, 360, trackCol, TFT_BLACK, false);
            if (sweep >= 360U) {
                s_screenManager->drawSmoothArc(120, 120, 117, 107, 0, 360, accent, TFT_BLACK, false);
            } else if (sweep > 0U) {
                s_screenManager->drawSmoothArc(120, 120, 117, 107, 180U, (180U + sweep) % 360U, accent, TFT_BLACK, true);
            }
        } else if (orb == 4 && s_hudRebootConfirm) {
            s_screenManager->drawSmoothArc(120, 120, 117, 105, 0, 360, accent, TFT_BLACK, false);
        } else {
            s_screenManager->drawSmoothArc(120, 120, 117, selected ? 108 : 113, 0, 360, selected ? accent : trackCol, TFT_BLACK, false);
        }
        s_screenManager->setFont(DEFAULT_FONT);

        const char *title = "";
        String mainVal = "";
        String subVal = "";
        const char *footerHint = nullptr;

        if (orb == 0) {
            if (s_hudBrightEdit) {
                title = s_hudBrightSaved ? "SAVED" : "ADJUST";
                int pct = static_cast<int>(roundf(s_screenManager->getBrightness() * 100.0f / 255.0f));
                mainVal = String(pct) + "%";
                subVal = s_hudBrightSaved ? "SAVED TO NVS" : "< -1/+1 >  OK: DONE";
                footerHint = s_hudBrightSaved ? "PERSISTED" : "HOLD M: SAVE";
            } else {
                title = "BRIGHT";
                int pct = static_cast<int>(roundf(s_screenManager->getBrightness() * 100.0f / 255.0f));
                mainVal = String(pct) + "%";
                subVal = "OK: ADJUST";
            }
        } else if (orb == 1) {
            title = s_widgetLocked ? "UNPIN" : "PIN VIEW";
            mainVal = s_widgetLocked ? "LOCKED" : "AUTO";
            subVal = s_widgetLocked ? "OK: UNLOCK" : "OK: LOCK";
        } else if (orb == 2) {
            title = "DISPLAY";
            mainVal = "SLEEP";
            subVal = "OK: SLEEP";
        } else if (orb == 3) {
            if (s_hudInfoView) {
                if (s_hudInfoPage == 0) {
                    title = "NETWORK";
                    mainVal = WiFi.localIP().toString();
                    subVal = String(WiFi.RSSI()) + " dBm · " + WiFi.SSID();
                } else if (s_hudInfoPage == 1) {
                    uint8_t c0 = getCoreLoadPct(0);
                    uint8_t c1 = getCoreLoadPct(1);
                    uint8_t tot = static_cast<uint8_t>((static_cast<uint16_t>(c0) + c1) / 2U);
                    title = "CPU LOAD";
                    mainVal = String(tot) + "%";
                    subVal = "C0 " + String(c0) + "%  C1 " + String(c1) + "%";
                } else if (s_hudInfoPage == 2) {
                    uint32_t freeKb = Utils::getDramFree() / 1024U;
                    uint32_t maxKb = Utils::getDramMaxBlock() / 1024U;
                    title = "MEMORY";
                    mainVal = String(freeKb) + " KB";
                    subVal = "MAX BLK " + String(maxKb) + " KB";
                } else {
                    uint32_t up = millis() / 1000UL;
                    uint32_t h = up / 3600UL;
                    uint32_t m = (up % 3600UL) / 60UL;
                    title = "SYSTEM";
                    mainVal = String(h) + "h " + String(m) + "m";
                    subVal = String("v") + VERSION + " · " + resetReasonToString(esp_reset_reason());
                }
            } else {
                title = "DEVICE";
                mainVal = WiFi.localIP().toString();
                subVal = "OK: STATS";
            }
        } else {
            if (s_hudRebootConfirm) {
                title = "CONFIRM";
                mainVal = "REBOOT?";
                subVal = "OK: YES · </>: NO";
                footerHint = "HOLD L: EXIT";
            } else {
                title = "SYSTEM";
                mainVal = "REBOOT";
                subVal = "OK: REBOOT";
            }
        }

        s_screenManager->setFontColor(selected ? accent : mutedCol, TFT_BLACK);
        s_screenManager->drawFittedString(title, 120, 56, 130, 20, Align::MiddleCenter);

        s_screenManager->setFontColor(selected ? TFT_WHITE : s_screenManager->color565(190, 198, 208), TFT_BLACK);
        s_screenManager->drawFittedString(mainVal, 120, 116, 180, (orb == 3 && (!s_hudInfoView || s_hudInfoPage == 0)) ? 24 : 38, Align::MiddleCenter);

        s_screenManager->setFontColor(mutedCol, TFT_BLACK);
        s_screenManager->drawFittedString(subVal, 120, 170, 156, 15, Align::MiddleCenter);

        if (selected && !(orb == 4 && s_hudRebootConfirm)) {
            s_screenManager->setFontColor(accent, TFT_BLACK);
            s_screenManager->drawCentreString("<", 20, 116, 18);
            s_screenManager->drawCentreString(">", 220, 116, 18);
        }

        if (orb == 3 && s_hudInfoView) {
            for (int p = 0; p < 4; p++) {
                int cx = 120 - 27 + p * 18;
                if (p == s_hudInfoPage) {
                    s_screenManager->fillCircle(cx, 202, 4, accent);
                } else {
                    s_screenManager->drawCircle(cx, 202, 4, trackCol);
                }
            }
        } else if (selected) {
            s_screenManager->setFontColor(s_screenManager->color565(115, 124, 138), TFT_BLACK);
            s_screenManager->drawFittedString(footerHint ? footerHint : "HOLD L: EXIT", 120, 202, 120, 12, Align::MiddleCenter);
        }
    }

    void drawHudAll() {
        for (int i = 0; i < NUM_SCREENS; i++) {
            drawHudOrb(i, i == s_hudIndex);
        }
    }

    void closeHudAndRedraw() {
        s_hudActive = false;
        s_hudBrightEdit = false;
        s_hudBrightSaved = false;
        s_hudRebootConfirm = false;
        s_hudInfoView = false;
        s_widgetCycleDelayPrev = millis();
        if (s_screenManager) {
            s_screenManager->clearAllScreens();
        }
        if (s_widgetSet) {
            s_widgetSet->drawCurrent(true);
        }
    }
} // namespace

bool MainHelper::isHudActive() {
    return s_hudActive;
}

bool MainHelper::isDisplaySleeping() {
    return s_displaySleeping;
}

String MainHelper::getDeviceHostname() {
    String raw(s_deviceHostname.c_str());
    raw.trim();
    String rawLower = raw;
    rawLower.toLowerCase();
    if (rawLower.endsWith(".local")) {
        raw.remove(raw.length() - 6);
    }
    String clean;
    for (size_t i = 0; i < raw.length() && clean.length() < 32; i++) {
        char c = raw.charAt(i);
        if (isalnum(static_cast<unsigned char>(c)) || c == '-') {
            clean += c;
        }
    }
    while (clean.startsWith("-")) {
        clean.remove(0, 1);
    }
    while (clean.endsWith("-")) {
        clean.remove(clean.length() - 1);
    }
    if (!clean.isEmpty()) {
        return clean;
    }
    String mac = WiFi.macAddress();
    mac.replace(":", "");
    return "InfoOrbs-" + mac.substring(mac.length() - 6);
}

void MainHelper::updateHud() {
    if (!s_hudActive) {
        return;
    }
    unsigned long now = millis();
    if (s_hudBrightEdit && s_hudBrightSaved && (now - s_hudBrightSavedMs >= 1800UL)) {
        s_hudBrightSaved = false;
        drawHudOrb(0, true);
    }
    if (now - s_hudLastActivityMs >= HUD_TIMEOUT_MS) {
        Log.infoln("Quick-Action HUD timed out");
        closeHudAndRedraw();
    }
}

void MainHelper::buttonPressed(uint8_t buttonId, ButtonState state) {
    if (state == BTN_NOTHING) {
        // nothing to do
        return;
    }
    if (s_displaySleeping) {
        Log.noticeln("Waking displays from sleep");
        s_displaySleeping = false;
        s_widgetCycleDelayPrev = millis();
        if (s_screenManager) {
            s_screenManager->clearAllScreens();
        }
        if (s_widgetSet) {
            s_widgetSet->drawCurrent(true);
        }
        return;
    }
    if (s_hudActive) {
        s_hudLastActivityMs = millis();
        if (s_hudRebootConfirm) {
            if (buttonId == BUTTON_MIDDLE && state == BTN_SHORT) {
                Log.noticeln("HUD -> Reboot confirmed");
                if (s_screenManager) {
                    s_screenManager->selectScreen(2);
                    s_screenManager->fillScreen(TFT_BLACK);
                    s_screenManager->setFont(DEFAULT_FONT);
                    s_screenManager->setFontColor(TFT_WHITE, TFT_BLACK);
                    s_screenManager->drawFittedString("REBOOTING...", 120, 120, 180, 28, Align::MiddleCenter);
                }
                delay(400);
                ESP.restart();
            } else if ((buttonId == BUTTON_LEFT || buttonId == BUTTON_RIGHT) && (state == BTN_SHORT || state == BTN_MEDIUM)) {
                s_hudRebootConfirm = false;
                drawHudOrb(4, true);
            } else if ((buttonId == BUTTON_LEFT || buttonId == BUTTON_MIDDLE) && state == BTN_LONG) {
                closeHudAndRedraw();
            }
            return;
        }
        if (s_hudBrightEdit) {
            int deltaPct = 0;
            if (buttonId == BUTTON_LEFT && state == BTN_SHORT) {
                deltaPct = -1;
            } else if (buttonId == BUTTON_RIGHT && state == BTN_SHORT) {
                deltaPct = 1;
            } else if (buttonId == BUTTON_LEFT && state == BTN_MEDIUM) {
                deltaPct = -5;
            } else if (buttonId == BUTTON_RIGHT && state == BTN_MEDIUM) {
                deltaPct = 5;
            } else if (buttonId == BUTTON_MIDDLE && state == BTN_MEDIUM) {
                uint8_t curB = s_screenManager ? s_screenManager->getBrightness() : static_cast<uint8_t>(constrain(s_isInNightMode ? s_dimBrightness : s_tftBrightness, 0, 255));
                const char *key = s_isInNightMode ? "dimBrightness" : "tftBrightness";
                if (s_isInNightMode) {
                    s_dimBrightness = curB;
                } else {
                    s_tftBrightness = curB;
                }
                if (s_configManager) {
                    s_configManager->putConfigInt(key, curB);
                }
                s_hudBrightSaved = true;
                s_hudBrightSavedMs = millis();
                Log.infoln("HUD brightness saved to NVS (%s=%u)", key, static_cast<unsigned int>(curB));
                drawHudOrb(0, true);
                return;
            } else if (buttonId == BUTTON_MIDDLE && state == BTN_SHORT) {
                s_hudBrightEdit = false;
                s_hudBrightSaved = false;
                drawHudOrb(0, true);
                return;
            } else if ((buttonId == BUTTON_LEFT || buttonId == BUTTON_MIDDLE) && state == BTN_LONG) {
                closeHudAndRedraw();
                return;
            }
            if (deltaPct != 0) {
                int curPct = s_screenManager ? static_cast<int>(roundf(s_screenManager->getBrightness() * 100.0f / 255.0f)) : 100;
                int nextPct = constrain(curPct + deltaPct, 1, 100);
                uint8_t nextB = static_cast<uint8_t>(constrain(static_cast<int>(roundf(nextPct * 255.0f / 100.0f)), 3, 255));
                if (s_isInNightMode) {
                    s_dimBrightness = nextB;
                } else {
                    s_tftBrightness = nextB;
                }
                s_hudBrightSaved = false;
                if (s_screenManager) {
                    s_screenManager->setBrightness(nextB);
                }
                Log.infoln("HUD brightness -> %d%% (%u)", nextPct, static_cast<unsigned int>(nextB));
                drawHudAll();
            }
            return;
        }
        if (s_hudInfoView) {
            if (buttonId == BUTTON_LEFT && state == BTN_SHORT) {
                s_hudInfoPage = (s_hudInfoPage + 3) % 4;
                drawHudOrb(3, true);
            } else if (buttonId == BUTTON_RIGHT && state == BTN_SHORT) {
                s_hudInfoPage = (s_hudInfoPage + 1) % 4;
                drawHudOrb(3, true);
            } else if (buttonId == BUTTON_MIDDLE && state == BTN_SHORT) {
                s_hudInfoView = false;
                drawHudOrb(3, true);
            } else if ((buttonId == BUTTON_LEFT || buttonId == BUTTON_MIDDLE) && state == BTN_LONG) {
                closeHudAndRedraw();
            }
            return;
        }
        if (buttonId == BUTTON_LEFT && state == BTN_SHORT) {
            uint8_t prev = s_hudIndex;
            s_hudIndex = (s_hudIndex + NUM_SCREENS - 1) % NUM_SCREENS;
            drawHudOrb(prev, false);
            drawHudOrb(s_hudIndex, true);
        } else if (buttonId == BUTTON_RIGHT && state == BTN_SHORT) {
            uint8_t prev = s_hudIndex;
            s_hudIndex = (s_hudIndex + 1) % NUM_SCREENS;
            drawHudOrb(prev, false);
            drawHudOrb(s_hudIndex, true);
        } else if (buttonId == BUTTON_MIDDLE && state == BTN_SHORT) {
            if (s_hudIndex == 0) {
                s_hudBrightEdit = true;
                drawHudOrb(0, true);
            } else if (s_hudIndex == 1) {
                s_hudActive = false;
                toggleWidgetLock(true);
            } else if (s_hudIndex == 2) {
                Log.noticeln("HUD -> Sleeping displays");
                s_hudActive = false;
                s_displaySleeping = true;
                if (s_screenManager) {
                    s_screenManager->fillAllScreens(TFT_BLACK);
                }
            } else if (s_hudIndex == 3) {
                s_hudInfoView = true;
                s_hudInfoPage = 0;
                drawHudOrb(3, true);
            } else if (s_hudIndex == 4) {
                s_hudRebootConfirm = true;
                drawHudOrb(4, true);
            }
        } else if ((buttonId == BUTTON_LEFT || buttonId == BUTTON_MIDDLE) && state == BTN_LONG) {
            closeHudAndRedraw();
        }
        return;
    }

    // Reset cycle timer whenever a button is pressed
    if (buttonId == BUTTON_LEFT && state == BTN_SHORT) {
        // Left short press cycles widgets backward
        Log.noticeln("Left button short pressed -> switch to prev Widget");
        s_widgetCycleDelayPrev = millis();
        s_widgetSet->prev();
    } else if (buttonId == BUTTON_RIGHT && state == BTN_SHORT) {
        // Right short press cycles widgets forward
        Log.noticeln("Right button short pressed -> switch to next Widget");
        s_widgetCycleDelayPrev = millis();
        s_widgetSet->next();
    } else if (buttonId == BUTTON_LEFT && state == BTN_LONG) {
        // Left long press opens the On-Device Quick-Action HUD
        Log.noticeln("Left button long pressed -> open Quick-Action HUD");
        s_hudActive = true;
        s_hudBrightEdit = false;
        s_hudBrightSaved = false;
        s_hudRebootConfirm = false;
        s_hudInfoView = false;
        s_hudIndex = 0;
        s_hudLastActivityMs = millis();
        drawHudAll();
    } else if (buttonId == BUTTON_RIGHT && state == BTN_LONG) {
        // Right long press locks/unlocks auto-rotate on the current widget
        toggleWidgetLock(true);
    } else {
        // Everything else that is not BTN_NOTHING will be forwarded to the current widget
        if (buttonId == BUTTON_LEFT) {
            Log.noticeln("Left button pressed, state=%d", state);
            s_widgetCycleDelayPrev = millis();
            s_widgetSet->buttonPressed(BUTTON_LEFT, state);
        } else if (buttonId == BUTTON_MIDDLE) {
            Log.noticeln("Middle button pressed, state=%d", state);
            s_widgetCycleDelayPrev = millis();
            s_widgetSet->buttonPressed(BUTTON_MIDDLE, state);
        } else if (buttonId == BUTTON_RIGHT) {
            Log.noticeln("Right button pressed, state=%d", state);
            s_widgetCycleDelayPrev = millis();
            s_widgetSet->buttonPressed(BUTTON_RIGHT, state);
        }
    }
}

void MainHelper::checkFactoryResetButton() {
    if (buttonLeft.pressedVeryLong()) {
        Log.noticeln("Left button very long press detected -> Erasing NVS");
        eraseNVSAndRestart();
    }
}

void MainHelper::checkButtons() {
    ButtonState leftState = buttonLeft.getState();
    if (leftState == BTN_VERY_LONG) {
        Log.noticeln("Left button very long press detected -> Erasing NVS");
        eraseNVSAndRestart();
        return;
    }
    if (leftState != BTN_NOTHING) {
        buttonPressed(BUTTON_LEFT, leftState);
    }
    ButtonState middleState = buttonMiddle.getState();
    if (middleState != BTN_NOTHING) {
        buttonPressed(BUTTON_MIDDLE, middleState);
    }
    ButtonState rightState = buttonRight.getState();
    if (rightState != BTN_NOTHING) {
        buttonPressed(BUTTON_RIGHT, rightState);
    }
}

void MainHelper::clearButtons() {
    buttonLeft.getState();
    buttonMiddle.getState();
    buttonRight.getState();
}

void MainHelper::checkCycleWidgets() {
    if (!s_widgetAutoCycle || s_widgetLocked || (s_nightPauseCycle && s_isInNightMode)) {
        s_widgetCycleDelayPrev = millis();
        return;
    }
    if (s_widgetSet && s_widgetCycleDelay > 0 &&
        (s_widgetCycleDelayPrev == 0 || (millis() - s_widgetCycleDelayPrev) >= static_cast<unsigned long>(s_widgetCycleDelay) * 1000UL)) {
        s_widgetSet->next();
        s_widgetCycleDelayPrev = millis();
    }
}

bool MainHelper::isWidgetLocked() {
    return s_widgetLocked;
}

void MainHelper::setWidgetLock(bool locked, bool showOverlay) {
    if (!s_widgetAutoCycle) {
        s_widgetLocked = false;
        Log.infoln("Widget lock ignored: auto-cycle is disabled");
        if (showOverlay && s_screenManager) {
            const int mid = NUM_SCREENS / 2;
            const int cx = ScreenCenterX;
            const int cy = ScreenCenterY;
            uint16_t accent = s_screenManager->color565(160, 170, 185);
            uint16_t bg = s_screenManager->color565(18, 20, 26);
            s_screenManager->selectScreen(mid);
            s_screenManager->fillCircle(cx, cy, 78, bg);
            s_screenManager->drawSmoothArc(cx, cy, 78, 74, 0, 360, accent, bg, false);
            s_screenManager->setFont(DEFAULT_FONT);
            s_screenManager->setFontColor(accent, bg);
            s_screenManager->drawCentreString("AUTO-CYCLE", cx, cy - 12, 16);
            s_screenManager->drawCentreString("OFF", cx, cy + 14, 18);
            uint32_t start = millis();
            while (millis() - start < 1200) {
                watchdogReset();
                delay(10);
            }
            if (s_widgetSet) {
                s_screenManager->clearScreen(mid);
                s_widgetSet->drawCurrent(true);
            }
        }
        return;
    }
    s_widgetLocked = locked;
    s_widgetCycleDelayPrev = millis();
    Log.noticeln("Widget auto-rotate %s", s_widgetLocked ? "LOCKED" : "UNLOCKED");

    if (showOverlay && s_screenManager) {
        const int mid = NUM_SCREENS / 2;
        const int cx = ScreenCenterX;
        const int cy = ScreenCenterY;
        uint16_t accent = s_widgetLocked ? s_screenManager->color565(255, 183, 77) : s_screenManager->color565(46, 220, 122);
        uint16_t bg = s_screenManager->color565(18, 20, 26);

        s_screenManager->selectScreen(mid);
        s_screenManager->fillCircle(cx, cy, 78, bg);
        s_screenManager->drawSmoothArc(cx, cy, 78, 74, 0, 360, accent, bg, false);

        // Simple geometric padlock icon centered above label
        if (s_widgetLocked) {
            s_screenManager->drawSmoothArc(cx, cy - 22, 13, 10, 90, 270, accent, bg, true);
        } else {
            s_screenManager->drawSmoothArc(cx + 6, cy - 26, 13, 10, 110, 260, accent, bg, true);
        }
        s_screenManager->fillRect(cx - 16, cy - 20, 32, 24, accent);
        s_screenManager->fillCircle(cx, cy - 10, 3, bg);
        s_screenManager->fillRect(cx - 1, cy - 9, 2, 6, bg);

        s_screenManager->setFont(DEFAULT_FONT);
        s_screenManager->setFontColor(accent, bg);
        s_screenManager->drawCentreString(s_widgetLocked ? "LOCKED" : "UNLOCKED", cx, cy + 26, 18);

        uint32_t start = millis();
        while (millis() - start < 1500) {
            watchdogReset();
            delay(10);
        }
        if (s_widgetSet) {
            s_screenManager->clearScreen(mid);
            s_widgetSet->drawCurrent(true);
        }
    }
}

void MainHelper::toggleWidgetLock(bool showOverlay) {
    setWidgetLock(!s_widgetLocked, showOverlay);
}

namespace {
    void fillButtonLabels(JsonObject out, const Widget *widget) {
        if (s_displaySleeping) {
            out["left.short"] = "Wake Screens";
            out["middle.short"] = "Wake Screens";
            out["right.short"] = "Wake Screens";
            return;
        }
        if (s_hudActive) {
            if (s_hudRebootConfirm) {
                out["left.short"] = "Cancel";
                out["middle.short"] = "Confirm Reboot";
                out["right.short"] = "Cancel";
                out["left.long"] = "Exit HUD";
                return;
            }
            if (s_hudBrightEdit) {
                out["left.short"] = "Bright -1%";
                out["middle.short"] = "Done";
                out["right.short"] = "Bright +1%";
                out["left.medium"] = "Bright -5%";
                out["middle.medium"] = "Save to NVS";
                out["right.medium"] = "Bright +5%";
                out["left.long"] = "Exit HUD";
                return;
            }
            if (s_hudInfoView) {
                out["left.short"] = "Prev Stat";
                out["middle.short"] = "Done";
                out["right.short"] = "Next Stat";
                out["left.long"] = "Exit HUD";
                return;
            }
            out["left.short"] = "< Prev";
            out["middle.short"] = "OK Select";
            out["right.short"] = "Next >";
            out["left.long"] = "Exit HUD";
            return;
        }
        out["left.short"] = "Prev Widget";
        out["right.short"] = "Next Widget";
        out["left.long"] = "Quick Menu";
        if (s_widgetAutoCycle) {
            out["right.long"] = s_widgetLocked ? "Unlock View" : "Lock View";
        }
        if (!widget) {
            return;
        }
        struct Slot {
            const char *key;
            uint8_t btn;
            ButtonState state;
        };
        static const Slot kSlots[] = {
            {"middle.short", BUTTON_MIDDLE, BTN_SHORT},
            {"left.medium", BUTTON_LEFT, BTN_MEDIUM},
            {"middle.medium", BUTTON_MIDDLE, BTN_MEDIUM},
            {"right.medium", BUTTON_RIGHT, BTN_MEDIUM},
            {"left.long", BUTTON_LEFT, BTN_LONG},
            {"middle.long", BUTTON_MIDDLE, BTN_LONG},
        };
        for (const auto &slot : kSlots) {
            const char *lbl = widget->getButtonLabel(slot.btn, slot.state);
            if (lbl && lbl[0] != '\0') {
                out[slot.key] = lbl;
            }
        }
    }
} // namespace

// Handle simulated button state
void MainHelper::handleEndpointButton() {
    if (s_wifiManager->server->hasArg("name") && s_wifiManager->server->hasArg("state")) {
        String inButton = s_wifiManager->server->arg("name");
        String inState = s_wifiManager->server->arg("state");
        uint8_t buttonId = Utils::stringToButtonId(inButton);
        ButtonState state = Utils::stringToButtonState(inState);

        if (buttonId != BUTTON_INVALID && state != BTN_NOTHING) {
            buttonPressed(buttonId, state);
            JsonDocument doc;
            doc["ok"] = true;
            doc["button"] = inButton;
            doc["state"] = inState;
            doc["active_widget"] = (s_widgetSet && s_widgetSet->getCurrent()) ? s_widgetSet->getCurrent()->getName() : "";
            doc["widget_index"] = s_widgetSet ? static_cast<int>(s_widgetSet->getCurrentIndex()) : -1;
            doc["widget_locked"] = s_widgetLocked;
            doc["auto_cycle"] = s_widgetAutoCycle;
            fillButtonLabels(doc["buttons"].to<JsonObject>(), s_widgetSet ? s_widgetSet->getCurrent() : nullptr);
            String out;
            serializeJson(doc, out);
            s_wifiManager->server->send(200, "application/json", out);
            return;
        }
    }
    s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid button or state\"}");
}

// Write a buffer in 2920-byte (2x MSS) chunks with TCP_NODELAY, aborting immediately
// on disconnect/EAGAIN stall so a dropped weak-WiFi client can never block Core 1 past TASK_WDT.
static bool writeAllSafe(WiFiClient &client, const char *data, size_t len) {
    constexpr size_t kChunk = 2920;
    size_t offset = 0;
    while (offset < len) {
        if (!client.connected()) {
            return false;
        }
        size_t n = min(kChunk, len - offset);
        size_t written = client.write(reinterpret_cast<const uint8_t *>(data + offset), n);
        if (written == 0) {
            client.stop();
            return false;
        }
        offset += written;
        MainHelper::watchdogReset();
    }
    return true;
}

static void sendProgmemSafe(const char *contentType, const char *data) {
    size_t total = strlen(data);
    WiFiClient client = s_wifiManager->server->client();
    client.setNoDelay(true);
    s_wifiManager->server->setContentLength(total);
    s_wifiManager->server->send(200, contentType, "");
    writeAllSafe(client, data, total);
}

static void sendTemplateChunked(const char *tmpl, const char *const *keys, const String *vals, size_t count) {
    // Pass 1: compute exact Content-Length (zero heap allocation, avoids chunked-encoding Nagle stalls)
    size_t total = 0;
    const char *p = tmpl;
    while (*p != '\0') {
        const char *hit = nullptr;
        size_t hitIdx = 0;
        for (size_t i = 0; i < count; i++) {
            const char *found = strstr(p, keys[i]);
            if (found && (!hit || found < hit)) {
                hit = found;
                hitIdx = i;
            }
        }
        if (!hit) {
            total += strlen(p);
            break;
        }
        total += static_cast<size_t>(hit - p) + vals[hitIdx].length();
        p = hit + strlen(keys[hitIdx]);
    }

    WiFiClient client = s_wifiManager->server->client();
    client.setNoDelay(true);
    s_wifiManager->server->setContentLength(total);
    s_wifiManager->server->send(200, "text/html", "");

    // Pass 2: stream segments directly from flash
    p = tmpl;
    while (*p != '\0') {
        const char *hit = nullptr;
        size_t hitIdx = 0;
        for (size_t i = 0; i < count; i++) {
            const char *found = strstr(p, keys[i]);
            if (found && (!hit || found < hit)) {
                hit = found;
                hitIdx = i;
            }
        }
        if (!hit) {
            writeAllSafe(client, p, strlen(p));
            break;
        }
        if (hit > p && !writeAllSafe(client, p, static_cast<size_t>(hit - p))) {
            return;
        }
        if (!vals[hitIdx].isEmpty() && !writeAllSafe(client, vals[hitIdx].c_str(), vals[hitIdx].length())) {
            return;
        }
        p = hit + strlen(keys[hitIdx]);
    }
}

// Show Controls page (Widget Switcher + Button Simulator)
void MainHelper::handleEndpointButtons() {
    String widgetBtns;
    if (s_widgetSet) {
        uint8_t count = s_widgetSet->getCount();
        uint8_t curIdx = s_widgetSet->getCurrentIndex();
        for (uint8_t i = 0; i < count; i++) {
            String name = escapeHtml(s_widgetSet->getNameAt(i));
            widgetBtns += "<button id='w" + String(i) + "' class='" + (i == curIdx ? "active" : "sec") +
                          "' onclick='selectWidget(" + String(i) + ")'>" + name + "</button>";
        }
    }

    JsonDocument btnDoc;
    fillButtonLabels(btnDoc.to<JsonObject>(), s_widgetSet ? s_widgetSet->getCurrent() : nullptr);
    String btnJson;
    serializeJson(btnDoc, btnJson);
    btnJson.replace("&", "\\u0026");
    btnJson.replace("<", "\\u003c");
    btnJson.replace(">", "\\u003e");

    static const char *const kKeys[6] = {"{{WIDGET_BUTTONS}}", "{{BUTTON_LABELS_JSON}}", "{{WIDGET_LOCKED}}", "{{AUTO_CYCLE_ENABLED}}", "{{BRIGHTNESS}}", "{{DISPLAY_SLEEPING}}"};
    const String vals[6] = {
        widgetBtns,
        btnJson,
        s_widgetLocked ? "true" : "false",
        s_widgetAutoCycle ? "true" : "false",
        String(s_screenManager ? s_screenManager->getBrightness() : static_cast<uint8_t>(constrain(s_tftBrightness, 0, 255))),
        s_displaySleeping ? "true" : "false"};
    sendTemplateChunked(WEB_HTML_CONTROLS, kKeys, vals, 6);
}

void MainHelper::handleEndpointLock() {
    if (s_wifiManager->server->hasArg("state")) {
        String st = s_wifiManager->server->arg("state");
        st.toLowerCase();
        if (st == "1" || st == "true" || st == "lock") {
            setWidgetLock(true, true);
        } else if (st == "0" || st == "false" || st == "unlock") {
            setWidgetLock(false, true);
        } else {
            toggleWidgetLock(true);
        }
    } else {
        toggleWidgetLock(true);
    }
    JsonDocument doc;
    doc["ok"] = true;
    doc["locked"] = s_widgetLocked;
    doc["auto_cycle"] = s_widgetAutoCycle;
    fillButtonLabels(doc["buttons"].to<JsonObject>(), s_widgetSet ? s_widgetSet->getCurrent() : nullptr);
    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointBrightness() {
    if (!s_wifiManager->server->hasArg("value")) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Missing value\"}");
        return;
    }
    int val = constrain(s_wifiManager->server->arg("value").toInt(), 0, 255);
    bool save = false;
    if (s_wifiManager->server->hasArg("save")) {
        String saveArg = s_wifiManager->server->arg("save");
        saveArg.toLowerCase();
        save = (saveArg == "1" || saveArg == "true");
    }

    if (s_isInNightMode) {
        s_dimBrightness = val;
        if (save && s_configManager) {
            s_configManager->putConfigInt("dimBrightness", val);
        }
    } else {
        s_tftBrightness = val;
        if (save && s_configManager) {
            s_configManager->putConfigInt("tftBrightness", val);
        }
    }

    if (!s_displaySleeping && !s_hudActive && s_screenManager) {
        if (s_screenManager->setBrightness(static_cast<uint8_t>(val)) && s_widgetSet) {
            s_widgetSet->setClearScreensOnDrawCurrent();
            if (Widget *cur = s_widgetSet->getCurrent()) {
                cur->requestDraw();
            }
        }
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["brightness"] = s_screenManager ? s_screenManager->getBrightness() : static_cast<uint8_t>(val);
    doc["sleeping"] = s_displaySleeping;
    doc["night_active"] = s_isInNightMode;
    doc["saved"] = save;
    fillButtonLabels(doc["buttons"].to<JsonObject>(), s_widgetSet ? s_widgetSet->getCurrent() : nullptr);
    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointSleep() {
    bool targetSleep = !s_displaySleeping;
    if (s_wifiManager->server->hasArg("state")) {
        String st = s_wifiManager->server->arg("state");
        st.toLowerCase();
        if (st == "1" || st == "true" || st == "sleep" || st == "on") {
            targetSleep = true;
        } else if (st == "0" || st == "false" || st == "wake" || st == "off") {
            targetSleep = false;
        }
    }

    if (targetSleep) {
        Log.noticeln("Portal -> Sleeping displays");
        s_displaySleeping = true;
        s_hudActive = false;
        s_hudBrightEdit = false;
        s_hudBrightSaved = false;
        s_hudRebootConfirm = false;
        s_hudInfoView = false;
        if (s_screenManager) {
            s_screenManager->fillAllScreens(TFT_BLACK);
        }
    } else {
        Log.noticeln("Portal -> Waking displays");
        s_displaySleeping = false;
        s_widgetCycleDelayPrev = millis();
        if (s_widgetSet) {
            s_widgetSet->setClearScreensOnDrawCurrent();
            if (Widget *cur = s_widgetSet->getCurrent()) {
                cur->requestDraw();
            }
        }
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["brightness"] = s_screenManager ? s_screenManager->getBrightness() : static_cast<uint8_t>(constrain(s_tftBrightness, 0, 255));
    doc["sleeping"] = s_displaySleeping;
    doc["night_active"] = s_isInNightMode;
    fillButtonLabels(doc["buttons"].to<JsonObject>(), s_widgetSet ? s_widgetSet->getCurrent() : nullptr);
    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointWidget() {
    if (!s_widgetSet || !s_wifiManager->server->hasArg("index")) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Missing index\"}");
        return;
    }
    int idx = s_wifiManager->server->arg("index").toInt();
    if (idx < 0 || idx >= s_widgetSet->getCount() || !s_widgetSet->select(static_cast<uint8_t>(idx))) {
        s_wifiManager->server->send(404, "application/json", "{\"ok\":false,\"error\":\"Invalid widget index\"}");
        return;
    }
    s_widgetCycleDelayPrev = millis();
    JsonDocument doc;
    doc["ok"] = true;
    doc["index"] = idx;
    doc["name"] = s_widgetSet->getNameAt(static_cast<uint8_t>(idx));
    fillButtonLabels(doc["buttons"].to<JsonObject>(), s_widgetSet->getCurrent());
    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointListFiles() {
    // Get the current directory from the query parameter or default to "/"
    String currentDir = normalizeDir(s_wifiManager->server->arg("dir"));
    if (!isSafeLittleFsPath(currentDir)) {
        s_wifiManager->server->send(400, "text/plain", "Invalid directory path.");
        return;
    }
    String escapedDir = escapeHtml(currentDir);

    String content = "<div class='card'><h3>Current Directory: " + escapedDir + "</h3>";

    // Add "Parent Directory" button
    if (currentDir != "/") {
        String parentDir = currentDir.substring(0, currentDir.lastIndexOf('/', currentDir.length() - 2) + 1);
        content += "<a class='btn sec' style='margin-bottom:10px;' href='/browse?dir=" + escapeHtml(parentDir) + "'>Back to Parent Directory</a>";
    }

    // List files and directories
    String openDir = stripTrailingSlash(currentDir);
    File dir = LittleFS.open(openDir);
    if (!dir || !dir.isDirectory()) {
        if (currentDir == "/splash/") {
            content += "<p style='color:#9aa7b8;font-size:13px;'>No boot splash images yet. Upload 240&times;240 JPEGs named <code>0.jpg</code>&ndash;<code>4.jpg</code> below to create <code>/splash/</code>.</p>";
        } else {
            content += "<p>Not a valid directory</p>";
        }
    } else {
        File file = dir.openNextFile();
        bool first = true;
        while (file) {
            if (file.isDirectory()) {
                if (first) {
                    first = false;
                    content += "<h3>Directories</h3><ul>";
                }
                String escapedName = escapeHtml(String(file.name()));
                content += "<li><a href='/browse?dir=" + escapedDir + escapedName + "/'>" + escapedName + "</a></li>";
            }
            file = dir.openNextFile();
        }
        if (!first) {
            content += "</ul>";
        }

        // List files in the current directory
        dir = LittleFS.open(openDir); // Reset to the beginning to list files
        file = dir.openNextFile();
        first = true;
        while (file) {
            if (!file.isDirectory()) {
                if (first) {
                    first = false;
                    content += "<h3 style='margin-top:12px;'>Files</h3>";
                }
                String fileName = String(file.name());
                String escapedName = escapeHtml(fileName);
                String escapedFilePath = escapedDir + escapedName;

                // Check if the file is a JPG for preview
                String previewHtml = "";
                if (fileName.endsWith(".jpg") || fileName.endsWith(".jpeg")) {
                    previewHtml = "<img class='preview' src='/download?path=" + escapedFilePath + "'>";
                }

                content += "<div class='file-item'><a href='/download?path=" + escapedFilePath + "' download>" + previewHtml + "</a>" +
                           "<span class='fname'>" + escapedName + "</span><span class='fsize'>" + String(file.size()) +
                           " B</span><button class='danger' data-file=\"" + escapedName + "\" data-dir=\"" + escapedDir +
                           "\" onclick=\"confirmDelete(this.dataset.file, this.dataset.dir)\">Delete</button></div>";
            }
            file = dir.openNextFile();
        }
    }
    content += "</div>";

    static const char *const kBrowseKeys[2] = {"{{BROWSE_CONTENT}}", "{{CURRENT_DIR}}"};
    const String browseVals[2] = {content, escapedDir};
    sendTemplateChunked(WEB_HTML_BROWSE, kBrowseKeys, browseVals, 2);
}

void MainHelper::handleEndpointDownloadFile() {
    String filePath = s_wifiManager->server->arg("path");
    if (!isSafeLittleFsPath(filePath)) {
        s_wifiManager->server->send(400, "text/plain", "Invalid file path.");
        return;
    }

    if (LittleFS.exists(filePath)) {
        File file = LittleFS.open(filePath, "r");
        if (file) {
            s_wifiManager->server->streamFile(file, "application/octet-stream");
            file.close();
        } else {
            s_wifiManager->server->send(500, "text/plain", "Failed to open file.");
        }
    } else {
        s_wifiManager->server->send(404, "text/plain", "File not found.");
    }
}

void MainHelper::handleEndpointFetchFilesFromURL() {
    String url = s_wifiManager->server->arg("url");
    String rawDir = s_wifiManager->server->arg("dir");
    url.trim();
    if (url.isEmpty() || rawDir.isEmpty()) {
        s_wifiManager->server->send(400, "text/html", "<h2>Invalid URL or directory</h2>");
        return;
    }
    String currentDir = normalizeDir(rawDir);
    if (!isSafeLittleFsPath(currentDir)) {
        s_wifiManager->server->send(400, "text/html", "<h2>Invalid directory path</h2>");
        return;
    }
    if (!url.startsWith("http://") && !url.startsWith("https://")) {
        url = "https://" + url;
    }
    if (url.startsWith("https://github.com/")) {
        // Replace GitHub web tree URLs with raw content URLs
        url.replace("https://github.com/", "https://raw.githubusercontent.com/");
        url.replace("/tree/", "/refs/heads/");
    }
    while (url.endsWith("/")) {
        url.remove(url.length() - 1);
    }

    String mkdirPath = stripTrailingSlash(currentDir);
    if (mkdirPath != "/" && !LittleFS.exists(mkdirPath)) {
        LittleFS.mkdir(mkdirPath);
    }

    int downloadedCount = 0;
    int failedCount = 0;

    // Download files 0.jpg to 11.jpg
    for (int i = 0; i <= 11; i++) {
        watchdogReset();
        String fileName = String(i) + ".jpg";
        String filePath = currentDir + fileName;
        String fileUrl = url + "/" + fileName;

        Log.noticeln("Downloading %s to %s", fileUrl.c_str(), filePath.c_str());

        HTTPClient http;
        if (http.begin(fileUrl)) {
            http.setTimeout(10000);
            int httpCode = http.GET();

            if (httpCode == HTTP_CODE_OK) {
                File file = LittleFS.open(filePath, "w");
                if (file) {
                    Stream &stream = http.getStream();
                    uint8_t buffer[128];
                    size_t sizeRead;
                    bool writeOk = true;

                    while ((sizeRead = stream.readBytes(buffer, sizeof(buffer))) > 0) {
                        watchdogReset();
                        if (file.write(buffer, sizeRead) != sizeRead) {
                            Log.errorln("Write failed (LittleFS full?) for: %s", filePath.c_str());
                            writeOk = false;
                            break;
                        }
                    }

                    size_t finalSize = file.size();
                    file.close();
                    if (writeOk) {
                        downloadedCount++;
                        Log.noticeln("Downloaded: %s (%u)", fileName.c_str(), static_cast<unsigned int>(finalSize));
                    } else {
                        LittleFS.remove(filePath);
                        failedCount++;
                    }
                } else {
                    failedCount++;
                    Log.errorln("Failed to open file for writing: %s", filePath.c_str());
                }
            } else {
                failedCount++;
                Log.errorln("Failed to download: %s (HTTP Code: %d)", fileUrl.c_str(), httpCode);
            }

            http.end();
        } else {
            failedCount++;
            Log.errorln("Failed to initialize HTTP connection for: %s", fileUrl.c_str());
        }
    }

    String escapedDir = escapeHtml(currentDir);
    if (downloadedCount == 0) {
        s_wifiManager->server->send(502, "text/html", "<h2>Failed to download files (0/12 succeeded).</h2><a href='/browse?dir=" + escapedDir + "'>Back to file list</a>");
    } else if (failedCount > 0) {
        s_wifiManager->server->send(200, "text/html", "<h2>Downloaded " + String(downloadedCount) + "/12 files (" + String(failedCount) + " failed).</h2><a href='/browse?dir=" + escapedDir + "'>Back to file list</a>");
    } else {
        s_wifiManager->server->send(200, "text/html", "<h2>Files downloaded successfully!</h2><a href='/browse?dir=" + escapedDir + "'>Back to file list</a>");
    }

    // Update ClockWidget (we might be showing the changed custom clock)
    if (s_widgetSet && s_widgetSet->getCurrent() && s_widgetSet->getCurrent()->getName() == "Clock") {
        s_widgetSet->setClearScreensOnDrawCurrent();
    }
}

void MainHelper::handleEndpointUploadFile() {
    static File fsUploadFile; // Persistent file object for the upload session
    static bool uploadWriteFailed = false;
    HTTPUpload &upload = s_wifiManager->server->upload();

    String uploadDir = normalizeDir(upload.name); // Use the name field as directory (because we can't read arg['dir'] here)
    if (!isSafeLittleFsPath(uploadDir) || upload.filename.indexOf('/') != -1 || upload.filename.indexOf('\\') != -1 || upload.filename.indexOf("..") != -1) {
        Log.errorln("Rejected unsafe upload path: %s / %s", upload.name.c_str(), upload.filename.c_str());
        return;
    }

    String filePath = uploadDir + upload.filename;

    if (upload.status == UPLOAD_FILE_START) {
        uploadWriteFailed = false;
        Log.noticeln("Upload Start: %s", filePath.c_str());

        // Ensure the directory exists (strip trailing slash for LittleFS.mkdir)
        String mkdirPath = stripTrailingSlash(uploadDir);
        if (mkdirPath != "/" && !LittleFS.exists(mkdirPath)) {
            LittleFS.mkdir(mkdirPath);
        }

        // Open the file for writing
        fsUploadFile = LittleFS.open(filePath, "w");
        if (!fsUploadFile) {
            Log.errorln("Failed to open file for writing: %s", filePath.c_str());
            uploadWriteFailed = true;
            return;
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (fsUploadFile && !uploadWriteFailed) {
            if (fsUploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
                Log.errorln("Write failed during upload (LittleFS full?): %s", filePath.c_str());
                uploadWriteFailed = true;
            }
        } else if (!uploadWriteFailed) {
            Log.errorln("File not open for writing during upload: %s", filePath.c_str());
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (fsUploadFile) {
            fsUploadFile.close();
            if (uploadWriteFailed) {
                LittleFS.remove(filePath);
                Log.errorln("Upload failed and removed incomplete file: %s", filePath.c_str());
            } else {
                Log.infoln("Upload End: %s", filePath.c_str());
                // If uploading a splash orb image (/splash/0..4.jpg), clear that orb's welcomeText slot
                if (uploadDir == "/splash" && upload.filename.length() == 5 &&
                    upload.filename[0] >= '0' && upload.filename[0] < ('0' + NUM_SCREENS) &&
                    upload.filename.endsWith(".jpg")) {
                    clearWelcomeTextSlot(upload.filename[0] - '0');
                }
            }
        } else {
            Log.errorln("Failed to close file: %s", filePath.c_str());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (fsUploadFile) {
            fsUploadFile.close();
            LittleFS.remove(filePath); // Clean up incomplete file
            Log.warningln("Upload Aborted: %s", filePath.c_str());
        }
    }
    // Update ClockWidget (we might be showing the changed custom clock)
    if (s_widgetSet && s_widgetSet->getCurrent() && s_widgetSet->getCurrent()->getName() == "Clock") {
        s_widgetSet->setClearScreensOnDrawCurrent();
    }
}

void MainHelper::handleEndpointDeleteFile() {
    String fileName = s_wifiManager->server->arg("file");
    String dir = normalizeDir(s_wifiManager->server->arg("dir"));
    if (!isSafeLittleFsPath(dir) || fileName.isEmpty() || fileName.indexOf('/') != -1 || fileName.indexOf('\\') != -1 || fileName.indexOf("..") != -1) {
        s_wifiManager->server->send(400, "text/plain", "Invalid file path.");
        return;
    }
    String filePath = dir + fileName;
    String escapedDir = escapeHtml(dir);

    if (LittleFS.exists(filePath)) {
        LittleFS.remove(filePath);
        Log.noticeln("File deleted: %s", filePath.c_str());
        s_wifiManager->server->send(200, "text/html", "<h2>File deleted successfully!</h2><a href='/browse?dir=" + escapedDir + "'>Back to file list</a>");
    } else {
        s_wifiManager->server->send(404, "text/html", "<h2>File not found</h2><a href='/browse?dir=" + escapedDir + "'>Back to file list</a>");
    }
}

void MainHelper::handleEndpointStatusJson() {
    JsonDocument doc;
    doc["version"] = VERSION;
    doc["pcb"] = PCB_VERSION;
    doc["branch"] = GIT_BRANCH;
    doc["commit"] = GIT_COMMIT_ID;
    doc["elf_sha"] = getElfSha16();
    doc["chip"] = String(ESP.getChipModel()) + " rev " + String(ESP.getChipRevision()) + " @ " + String(ESP.getCpuFreqMHz()) + "MHz";
    doc["sdk"] = ESP.getSdkVersion();
    doc["uptime_s"] = millis() / 1000UL;
    doc["reset_reason"] = resetReasonToString(esp_reset_reason());
    doc["portal_auth"] = isPortalAuthActive();

    JsonObject cpu = doc["cpu"].to<JsonObject>();
    uint8_t c0 = getCoreLoadPct(0);
    uint8_t c1 = getCoreLoadPct(1);
    cpu["core0"] = c0;
    cpu["core1"] = c1;
    cpu["total"] = static_cast<uint8_t>((c0 + c1) / 2);

    JsonObject heap = doc["heap"].to<JsonObject>();
    uint32_t heapTotal = Utils::getDramTotal();
    uint32_t heapFree = Utils::getDramFree();
    heap["used"] = (heapTotal > heapFree) ? (heapTotal - heapFree) : 0U;
    heap["free"] = heapFree;
    heap["min_free"] = Utils::getDramMinFree();
    heap["largest_block"] = Utils::getDramMaxBlock();
    heap["total"] = heapTotal;

    JsonObject flash = doc["flash"].to<JsonObject>();
    uint32_t sketchUsed = ESP.getSketchSize();
    uint32_t sketchTotal = ESP.getFreeSketchSpace();
    if (sketchTotal < sketchUsed) {
        sketchTotal = sketchUsed;
    }
    flash["sketch_used"] = sketchUsed;
    flash["sketch_total"] = sketchTotal;
    flash["chip_size"] = ESP.getFlashChipSize();

    JsonObject wifi = doc["wifi"].to<JsonObject>();
    wifi["ssid"] = WiFi.SSID();
    wifi["ip"] = WiFi.localIP().toString();
    wifi["gateway"] = WiFi.gatewayIP().toString();
    wifi["subnet"] = WiFi.subnetMask().toString();
    wifi["dns"] = WiFi.dnsIP().toString();
    wifi["mac"] = WiFi.macAddress();
    wifi["channel"] = WiFi.channel();
    wifi["rssi"] = WiFi.RSSI();
    wifi["tx_power"] = static_cast<int>(WiFi.getTxPower());
    wifi["hostname"] = WiFi.getHostname() ? WiFi.getHostname() : "";

    JsonObject display = doc["display"].to<JsonObject>();
    Widget *cur = s_widgetSet ? s_widgetSet->getCurrent() : nullptr;
    display["active_widget"] = cur ? cur->getName() : String("None");
    display["brightness"] = s_screenManager ? s_screenManager->getBrightness() : 0;
    display["sleeping"] = s_displaySleeping;
    display["night_mode"] = s_nightMode;
    display["night_active"] = s_isInNightMode;
    display["night_schedule"] = (s_nightSchedule == 1) ? "sun" : "fixed";
    int diagStartMin = 0, diagEndMin = 0, diagRiseMin = -1, diagSetMin = -1;
    const char *diagSource = "fixed";
    resolveNightWindow(diagStartMin, diagEndMin, diagRiseMin, diagSetMin, diagSource);
    display["night_source"] = diagSource;
    display["night_start"] = formatHourMinute(diagStartMin / 60, diagStartMin % 60).c_str();
    display["night_end"] = formatHourMinute(diagEndMin / 60, diagEndMin % 60).c_str();
    if (diagRiseMin >= 0 && diagSetMin >= 0) {
        display["sunrise"] = formatHourMinute(diagRiseMin / 60, diagRiseMin % 60).c_str();
        display["sunset"] = formatHourMinute(diagSetMin / 60, diagSetMin % 60).c_str();
    }
    display["widget_locked"] = s_widgetLocked;
    display["auto_cycle_delay"] = s_widgetAutoCycle ? s_widgetCycleDelay : 0;
    fillButtonLabels(display["buttons"].to<JsonObject>(), cur);

    JsonObject timeObj = doc["time"].to<JsonObject>();
    GlobalTime *gt = GlobalTime::getInstance();
    timeObj["local"] = gt ? gt->getTime() : String("");
    timeObj["epoch"] = gt ? static_cast<long>(gt->getUnixEpoch()) : 0L;
    timeObj["tz_offset"] = gt ? gt->getTimeZoneOffset() : -1;
    timeObj["tz_location"] = s_timezoneLocation.c_str();

    JsonObject fs = doc["littlefs"].to<JsonObject>();
    fs["used"] = static_cast<unsigned long>(LittleFS.usedBytes());
    fs["total"] = static_cast<unsigned long>(LittleFS.totalBytes());

    JsonObject tasks = doc["tasks"].to<JsonObject>();
    tasks["queued"] = TaskManager::requestQueue ? static_cast<unsigned int>(uxQueueMessagesWaiting(TaskManager::requestQueue)) : 0U;
    tasks["responses_pending"] = TaskManager::responseQueue ? static_cast<unsigned int>(uxQueueMessagesWaiting(TaskManager::responseQueue)) : 0U;
    tasks["active"] = TaskManager::activeRequests.load();
    tasks["max_concurrent"] = TaskManager::maxConcurrentRequests.load();

    doc["reboot_history_enabled"] = s_rebootHistoryEnabled;
    JsonArray histArr = doc["reboot_history"].to<JsonArray>();
    if (!s_rebootHistoryCache.isEmpty() && s_rebootHistoryCache != "[]") {
        JsonDocument hdoc;
        if (!deserializeJson(hdoc, s_rebootHistoryCache) && hdoc.is<JsonArray>()) {
            for (JsonVariant v : hdoc.as<JsonArray>()) {
                histArr.add(v);
            }
        }
    }

    String json;
    serializeJson(doc, json);
    s_wifiManager->server->send(200, "application/json", json);
}

void MainHelper::handleEndpointRebootsClear() {
    if (LittleFS.exists(kRebootHistoryPath)) {
        LittleFS.remove(kRebootHistoryPath);
    }
    s_rebootHistoryCache = "[]";
    s_wifiManager->server->send(200, "application/json", "{\"ok\":true}");
}

void MainHelper::handleEndpointStatus() {
    sendProgmemSafe("text/html", WEB_HTML_STATUS);
}

void MainHelper::handleEndpointBackup() {
    sendProgmemSafe("text/html", WEB_HTML_BACKUP);
}

void MainHelper::handleEndpointBackupExport() {
    if (!s_configManager) {
        s_wifiManager->server->send(500, "text/plain", "ConfigManager unavailable");
        return;
    }
    String json = s_configManager->exportJson();
    s_wifiManager->server->sendHeader("Content-Disposition", "attachment; filename=\"infoorbs-config.json\"");
    s_wifiManager->server->send(200, "application/json", json);
}

void MainHelper::handleEndpointBackupImport() {
    if (!s_configManager) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"ConfigManager unavailable\"}");
        return;
    }
    String ct = s_wifiManager->server->header("Content-Type");
    ct.toLowerCase();
    ct.trim();
    if (!ct.startsWith("application/json")) {
        s_wifiManager->server->send(415, "application/json", "{\"ok\":false,\"error\":\"Content-Type must be application/json\"}");
        return;
    }
    String body = s_wifiManager->server->arg("plain");
    if (body.isEmpty()) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Empty request body\"}");
        return;
    }
    int applied = 0;
    String errorMsg;
    if (s_configManager->importJson(body, applied, errorMsg)) {
        JsonDocument resp;
        resp["ok"] = true;
        resp["applied"] = applied;
        String out;
        serializeJson(resp, out);
        s_wifiManager->server->send(200, "application/json", out);
    } else {
        JsonDocument resp;
        resp["ok"] = false;
        resp["error"] = errorMsg;
        String out;
        serializeJson(resp, out);
        s_wifiManager->server->send(400, "application/json", out);
    }
}

namespace {
    String sanitizeProfileName(String raw) {
        raw.trim();
        String out;
        for (size_t i = 0; i < raw.length() && out.length() < 24; i++) {
            char c = raw.charAt(i);
            if (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ') {
                out += c;
            }
        }
        out.trim();
        return out;
    }

    String profilePathForName(const String &cleanName) {
        return "/profiles/" + cleanName + ".json";
    }
} // namespace

void MainHelper::handleEndpointProfilesList() {
    JsonDocument doc;
    std::string active = s_configManager ? s_configManager->getConfigString("activeProfile", "") : "";
    doc["active"] = active.c_str();
    JsonArray arr = doc["profiles"].to<JsonArray>();

    struct ProfileEntry {
        String name;
        size_t size;
    };
    std::vector<ProfileEntry> entries;

    if (LittleFS.exists("/profiles")) {
        File dir = LittleFS.open("/profiles");
        if (dir && dir.isDirectory()) {
            File f = dir.openNextFile();
            while (f) {
                if (!f.isDirectory()) {
                    String fname = String(f.name());
                    int slash = fname.lastIndexOf('/');
                    if (slash >= 0) {
                        fname = fname.substring(slash + 1);
                    }
                    if (fname.endsWith(".json")) {
                        String pname = fname.substring(0, fname.length() - 5);
                        if (!pname.isEmpty()) {
                            entries.push_back({pname, f.size()});
                        }
                    }
                }
                f = dir.openNextFile();
            }
        }
    }

    std::sort(entries.begin(), entries.end(), [](const ProfileEntry &a, const ProfileEntry &b) {
        return a.name.compareTo(b.name) < 0;
    });

    for (const auto &e : entries) {
        JsonObject o = arr.add<JsonObject>();
        o["name"] = e.name;
        o["size"] = e.size;
    }

    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointProfilesSave() {
    if (!s_configManager) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"ConfigManager unavailable\"}");
        return;
    }
    String ct = s_wifiManager->server->header("Content-Type");
    ct.toLowerCase();
    ct.trim();
    if (!ct.startsWith("application/json")) {
        s_wifiManager->server->send(415, "application/json", "{\"ok\":false,\"error\":\"Content-Type must be application/json\"}");
        return;
    }
    String name = sanitizeProfileName(s_wifiManager->server->arg("name"));
    if (name.isEmpty()) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Profile name must contain letters or numbers (max 24 chars)\"}");
        return;
    }
    if (!LittleFS.exists("/profiles")) {
        LittleFS.mkdir("/profiles");
    }
    String path = profilePathForName(name);
    String json = s_configManager->exportJson(true);
    File f = LittleFS.open(path, "w");
    if (!f) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to open profile file\"}");
        return;
    }
    size_t written = f.print(json);
    f.close();
    if (written == 0) {
        LittleFS.remove(path);
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to write profile (LittleFS full?)\"}");
        return;
    }
    s_configManager->putConfigString("activeProfile", name.c_str());
    Log.infoln("Saved config profile '%s' (%u bytes)", name.c_str(), static_cast<unsigned int>(written));
    JsonDocument resp;
    resp["ok"] = true;
    resp["name"] = name;
    resp["size"] = written;
    String out;
    serializeJson(resp, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointProfilesLoad() {
    if (!s_configManager) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"ConfigManager unavailable\"}");
        return;
    }
    String ct = s_wifiManager->server->header("Content-Type");
    ct.toLowerCase();
    ct.trim();
    if (!ct.startsWith("application/json")) {
        s_wifiManager->server->send(415, "application/json", "{\"ok\":false,\"error\":\"Content-Type must be application/json\"}");
        return;
    }
    String name = sanitizeProfileName(s_wifiManager->server->arg("name"));
    String path = profilePathForName(name);
    if (name.isEmpty() || !LittleFS.exists(path)) {
        s_wifiManager->server->send(404, "application/json", "{\"ok\":false,\"error\":\"Profile not found\"}");
        return;
    }
    File f = LittleFS.open(path, "r");
    if (!f) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to read profile\"}");
        return;
    }
    String json = f.readString();
    f.close();

    int applied = 0;
    String errorMsg;
    if (s_configManager->importJson(json, applied, errorMsg, true)) {
        s_configManager->putConfigString("activeProfile", name.c_str());
        Log.infoln("Loaded config profile '%s' (%d settings applied)", name.c_str(), applied);
        JsonDocument resp;
        resp["ok"] = true;
        resp["name"] = name;
        resp["applied"] = applied;
        String out;
        serializeJson(resp, out);
        s_wifiManager->server->send(200, "application/json", out);
    } else {
        JsonDocument resp;
        resp["ok"] = false;
        resp["error"] = errorMsg;
        String out;
        serializeJson(resp, out);
        s_wifiManager->server->send(400, "application/json", out);
    }
}

void MainHelper::handleEndpointProfilesDelete() {
    String name = sanitizeProfileName(s_wifiManager->server->arg("name"));
    String path = profilePathForName(name);
    if (name.isEmpty() || !LittleFS.exists(path)) {
        s_wifiManager->server->send(404, "application/json", "{\"ok\":false,\"error\":\"Profile not found\"}");
        return;
    }
    if (!LittleFS.remove(path)) {
        s_wifiManager->server->send(500, "application/json", "{\"ok\":false,\"error\":\"Failed to delete profile\"}");
        return;
    }
    if (s_configManager && s_configManager->getConfigString("activeProfile", "") == std::string(name.c_str())) {
        s_configManager->putConfigString("activeProfile", "");
    }
    Log.infoln("Deleted config profile '%s'", name.c_str());
    s_wifiManager->server->send(200, "application/json", "{\"ok\":true}");
}

void MainHelper::handleEndpointProfilesDownload() {
    String name = sanitizeProfileName(s_wifiManager->server->arg("name"));
    String path = profilePathForName(name);
    if (name.isEmpty() || !LittleFS.exists(path)) {
        s_wifiManager->server->send(404, "text/plain", "Profile not found");
        return;
    }
    File f = LittleFS.open(path, "r");
    if (!f) {
        s_wifiManager->server->send(500, "text/plain", "Failed to open profile");
        return;
    }
    s_wifiManager->server->sendHeader("Content-Disposition", "attachment; filename=\"infoorbs-profile-" + name + ".json\"");
    s_wifiManager->server->streamFile(f, "application/json");
    f.close();
}

void MainHelper::handleEndpointLogs() {
    int curLevel = Log.getLevel();
    String opts;
    static const char *const kLevelNames[7] = {"Silent (0)", "Fatal (1)", "Error (2)", "Warning (3)", "Info (4)", "Trace (5)", "Verbose (6)"};
    for (int i = 0; i <= 6; i++) {
        opts += "<option value='" + String(i) + "'" + (i == curLevel ? " selected" : "") + ">" + String(kLevelNames[i]) + "</option>";
    }

    static const char *const kLogKeys[1] = {"{{LEVEL_OPTIONS}}"};
    const String logVals[1] = {opts};
    sendTemplateChunked(WEB_HTML_LOGS, kLogKeys, logVals, 1);
}

void MainHelper::handleEndpointLogsRaw() {
    s_wifiManager->server->send(200, "text/plain", LogBuffer::getInstance().getText());
}

void MainHelper::handleEndpointLogsClear() {
    LogBuffer::getInstance().clear();
    s_wifiManager->server->send(200, "text/plain", "OK");
}

void MainHelper::handleEndpointLogsLevel() {
    if (!s_wifiManager->server->hasArg("level")) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Missing level\"}");
        return;
    }
    int lvl = s_wifiManager->server->arg("level").toInt();
    if (lvl < LOG_LEVEL_SILENT || lvl > LOG_LEVEL_VERBOSE) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"Level out of range (0-6)\"}");
        return;
    }
    static const char *const kLevelNames[7] = {"Silent", "Fatal", "Error", "Warning", "Info", "Trace", "Verbose"};
    Log.setLevel(lvl);
    Log.noticeln("Log level changed to %s (%d)", kLevelNames[lvl], lvl);
    JsonDocument doc;
    doc["ok"] = true;
    doc["level"] = lvl;
    doc["name"] = kLevelNames[lvl];
    String out;
    serializeJson(doc, out);
    s_wifiManager->server->send(200, "application/json", out);
}

void MainHelper::handleEndpointStockValidate() {
#if INCLUDE_STOCK == WIDGET_DISABLED
    s_wifiManager->server->send(404, "application/json", "{\"ok\":false,\"error\":\"Stock widget is disabled in firmware\"}");
    return;
#else
    #ifndef STOCK_API_URL
        #define STOCK_API_URL "https://api.twelvedata.com/quote"
    #endif
    String rawList = s_wifiManager->server->arg("symbols");
    if (rawList.isEmpty()) {
        rawList = s_wifiManager->server->arg("plain");
    }
    rawList.trim();
    if (rawList.isEmpty()) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"No symbols provided\"}");
        return;
    }

    constexpr size_t kMaxSymbols = 15;
    std::vector<String> symbols;
    size_t pos = 0;
    size_t len = rawList.length();
    while (pos <= len && symbols.size() < kMaxSymbols) {
        int comma = rawList.indexOf(',', static_cast<unsigned int>(pos));
        size_t end = (comma >= 0) ? static_cast<size_t>(comma) : len;
        String raw = rawList.substring(pos, end);
        raw.trim();

        String clean;
        clean.reserve(raw.length());
        bool prevSpace = false;
        for (size_t i = 0; i < raw.length(); i++) {
            char ch = raw[i];
            if (isAlphaNumeric(ch) || ch == '.' || ch == ':' || ch == '-' || ch == '/' || ch == '_' || ch == '&' || ch == '=') {
                clean += ch;
                prevSpace = false;
            } else if (ch == ' ' && !prevSpace && !clean.isEmpty()) {
                clean += ch;
                prevSpace = true;
            }
        }
        clean.trim();

        if (!clean.isEmpty()) {
            bool dup = false;
            for (const auto &existing : symbols) {
                if (existing.equalsIgnoreCase(clean)) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                symbols.push_back(clean);
            }
        }

        if (comma < 0) {
            break;
        }
        pos = end + 1;
    }

    if (symbols.empty()) {
        s_wifiManager->server->send(400, "application/json", "{\"ok\":false,\"error\":\"No valid symbols to test\"}");
        return;
    }

    // Serialize against TaskManager TLS requests so two WiFiClientSecure buffers never overlap
    bool gotSem = false;
    if (taskSemaphore != nullptr) {
        for (int tries = 0; tries < 30; tries++) {
            watchdogReset();
            if (xSemaphoreTake(taskSemaphore, pdMS_TO_TICKS(100)) == pdTRUE) {
                gotSem = true;
                break;
            }
        }
        if (!gotSem) {
            s_wifiManager->server->send(503, "application/json", "{\"ok\":false,\"error\":\"Device busy with another network request; try again\"}");
            return;
        }
    }

    JsonDocument respDoc;
    respDoc["ok"] = true;
    JsonArray results = respDoc["results"].to<JsonArray>();

    // Split into normal batchable symbols (5 per request) and '&'-parameterized symbols (individual)
    std::vector<String> batchable;
    std::vector<String> individual;
    for (const auto &sym : symbols) {
        if (sym.indexOf('&') != -1) {
            individual.push_back(sym);
        } else {
            batchable.push_back(sym);
        }
    }

    JsonDocument filter;
    filter["symbol"] = true;
    filter["name"] = true;
    filter["close"] = true;
    filter["currency"] = true;
    filter["status"] = true;
    filter["code"] = true;
    filter["message"] = true;
    JsonObject wild = filter["*"].to<JsonObject>();
    wild["symbol"] = true;
    wild["name"] = true;
    wild["close"] = true;
    wild["currency"] = true;
    wild["status"] = true;
    wild["code"] = true;
    wild["message"] = true;

    auto appendSymbolResult = [&](const String &inputSym, JsonVariantConst quoteObj) {
        JsonObject item = results.add<JsonObject>();
        item["input"] = inputSym;
        if (quoteObj.isNull() || !quoteObj.is<JsonObjectConst>()) {
            item["ok"] = false;
            item["error"] = "Missing quote response";
            return;
        }
        bool isApiErr = (quoteObj["status"] == "error") || !quoteObj["code"].isNull();
        if (isApiErr) {
            item["ok"] = false;
            int code = quoteObj["code"].as<int>();
            if (code != 0) {
                item["code"] = code;
            }
            item["error"] = quoteObj["message"].is<const char *>() ? quoteObj["message"].as<const char *>() : "Invalid symbol";
            return;
        }
        if (quoteObj["close"].isNull() || !quoteObj["symbol"].is<const char *>()) {
            item["ok"] = false;
            item["error"] = "Incomplete quote data";
            return;
        }
        item["ok"] = true;
        item["symbol"] = quoteObj["symbol"].as<const char *>();
        if (quoteObj["name"].is<const char *>()) {
            item["name"] = quoteObj["name"].as<const char *>();
        }
        item["price"] = Utils::formatFloat(quoteObj["close"].as<float>(), 2);
        item["currency"] = quoteObj["currency"].is<const char *>() ? quoteObj["currency"].as<const char *>() : "USD";
    };

    {
        WiFiClientSecure client;
        client.setInsecure();
        HTTPClient http;
        http.setReuse(true);
        http.setConnectTimeout(5000);
        http.setTimeout(8000);

        auto runBatch = [&](const std::vector<String> &group) {
            watchdogReset();
            String symParam;
            for (size_t i = 0; i < group.size(); i++) {
                String enc = group[i];
                enc.replace(" ", "%20");
                if (i > 0) {
                    symParam += ",";
                }
                symParam += enc;
            }
            String url = String(STOCK_API_URL) + "?apikey=" + String(STOCK_API_KEY) + "&symbol=" + symParam;
            Log.infoln("Validating stock symbol(s): %s", symParam.c_str());

            if (!http.begin(client, url)) {
                for (const auto &s : group) {
                    JsonObject item = results.add<JsonObject>();
                    item["input"] = s;
                    item["ok"] = false;
                    item["error"] = "HTTP client init failed";
                }
                return;
            }

            int httpCode = http.GET();
            if (httpCode != HTTP_CODE_OK) {
                http.end();
                for (const auto &s : group) {
                    JsonObject item = results.add<JsonObject>();
                    item["input"] = s;
                    item["ok"] = false;
                    item["code"] = httpCode;
                    item["error"] = String("HTTP error ") + String(httpCode);
                }
                return;
            }

            String payload = http.getString();
            http.end();

            JsonDocument doc;
            DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
            if (err) {
                for (const auto &s : group) {
                    JsonObject item = results.add<JsonObject>();
                    item["input"] = s;
                    item["ok"] = false;
                    item["error"] = String("JSON parse error: ") + err.c_str();
                }
                return;
            }

            if ((doc["status"] == "error") || !doc["code"].isNull()) {
                for (const auto &s : group) {
                    appendSymbolResult(s, doc.as<JsonVariantConst>());
                }
                return;
            }

            if (!doc["close"].isNull() && !doc["close"].is<JsonObjectConst>() && doc["symbol"].is<const char *>()) {
                for (const auto &s : group) {
                    appendSymbolResult(s, doc.as<JsonVariantConst>());
                }
                return;
            }

            JsonObjectConst rootObj = doc.as<JsonObjectConst>();
            for (const auto &s : group) {
                JsonVariantConst quoteObj = rootObj[s];
                if (quoteObj.isNull()) {
                    String upper = s;
                    upper.toUpperCase();
                    quoteObj = rootObj[upper];
                }
                if (quoteObj.isNull()) {
                    for (JsonPairConst kv : rootObj) {
                        String keyStr(kv.key().c_str());
                        if (keyStr.equalsIgnoreCase(s)) {
                            quoteObj = kv.value();
                            break;
                        }
                        if (kv.value().is<JsonObjectConst>() && kv.value()["symbol"].is<const char *>()) {
                            String nestedSym(kv.value()["symbol"].as<const char *>());
                            if (nestedSym.equalsIgnoreCase(s)) {
                                quoteObj = kv.value();
                                break;
                            }
                        }
                    }
                }
                appendSymbolResult(s, quoteObj);
            }
        };

        for (size_t i = 0; i < batchable.size(); i += 5) {
            std::vector<String> chunk;
            for (size_t j = i; j < batchable.size() && j < i + 5; j++) {
                chunk.push_back(batchable[j]);
            }
            runBatch(chunk);
        }
        for (const auto &sym : individual) {
            std::vector<String> single;
            single.push_back(sym);
            runBatch(single);
        }
    }

    if (gotSem) {
        xSemaphoreGive(taskSemaphore);
    }

    String out;
    serializeJson(respDoc, out);
    s_wifiManager->server->send(200, "application/json", out);
#endif
}

namespace {
    class PortalAuthHandler : public RequestHandler {
    public:
        bool canHandle(HTTPMethod requestMethod, String requestUri) override {
            return isAuthRequired() || isStateChangingRequest(requestMethod, requestUri);
        }

        bool canUpload(String uri) override {
            for (RequestHandler *h = next(); h != nullptr; h = h->next()) {
                if (h->canUpload(uri)) {
                    return true;
                }
            }
            return false;
        }

        bool handle(WebServer &server, HTTPMethod requestMethod, String requestUri) override {
            if (requestUri == "/logout") {
                server.requestAuthentication(BASIC_AUTH, "Info Orbs", "Logged out");
                return true;
            }
            if (!isAuthorized(server, requestUri)) {
                if (server.hasHeader("X-API-Key")) {
                    server.send(401, "application/json", "{\"ok\":false,\"error\":\"Invalid API key\"}");
                } else {
                    server.requestAuthentication(BASIC_AUTH, "Info Orbs", "Authentication required");
                }
                return true;
            }
            if (isStateChangingRequest(requestMethod, requestUri) && !isSameOriginAllowed(server, requestUri)) {
                server.send(403, "application/json", "{\"ok\":false,\"error\":\"Cross-site request blocked\"}");
                return true;
            }
            for (RequestHandler *h = next(); h != nullptr; h = h->next()) {
                if (h->canHandle(requestMethod, requestUri)) {
                    return h->handle(server, requestMethod, requestUri);
                }
            }
            return false;
        }

        void upload(WebServer &server, String requestUri, HTTPUpload &upload) override {
            if (!isAuthorized(server, requestUri) || !isSameOriginAllowed(server, requestUri)) {
                return;
            }
            for (RequestHandler *h = next(); h != nullptr; h = h->next()) {
                if (h->canUpload(requestUri)) {
                    h->upload(server, requestUri, upload);
                    return;
                }
            }
        }

    private:
        static bool isStateChangingRequest(HTTPMethod method, const String &uri) {
            if (method != HTTP_GET && method != HTTP_HEAD && method != HTTP_OPTIONS) {
                return true;
            }
            return uri == "/paramsave" || uri == "/wifisave" || uri == "/delete" ||
                   uri == "/button" || uri == "/widget" || uri == "/lock" ||
                   uri == "/backup/import" || uri == "/upload" || uri == "/fetchFromUrl" ||
                   uri == "/boot/preview";
        }

        static String extractAuthority(const String &url) {
            int schemeEnd = url.indexOf("://");
            if (schemeEnd < 0) {
                return "";
            }
            int start = schemeEnd + 3;
            int end = url.length();
            for (int i = start; i < static_cast<int>(url.length()); i++) {
                char c = url.charAt(i);
                if (c == '/' || c == '?' || c == '#') {
                    end = i;
                    break;
                }
            }
            String auth = url.substring(start, end);
            auth.toLowerCase();
            auth.trim();
            return auth;
        }

        static bool isSameOriginAllowed(WebServer &server, const String &requestUri) {
            // Non-browser API-key clients (or CORS-preflighted X-API-Key requests) are exempt
            if (!s_portalApiKey.empty() && isApiKeyAllowedUri(requestUri) && server.hasHeader("X-API-Key") &&
                equalsConstantTime(server.header("X-API-Key"), s_portalApiKey)) {
                return true;
            }

            if (server.hasHeader("Sec-Fetch-Site")) {
                String sfs = server.header("Sec-Fetch-Site");
                sfs.toLowerCase();
                sfs.trim();
                if (!sfs.isEmpty() && sfs != "same-origin" && sfs != "none") {
                    return false;
                }
            }

            String host = server.header("Host");
            host.toLowerCase();
            host.trim();

            if (server.hasHeader("Origin")) {
                String origin = server.header("Origin");
                origin.trim();
                if (origin.isEmpty() || origin.equalsIgnoreCase("null") || host.isEmpty()) {
                    return false;
                }
                return extractAuthority(origin) == host;
            }

            if (server.hasHeader("Referer")) {
                String referer = server.header("Referer");
                referer.trim();
                if (referer.isEmpty() || host.isEmpty()) {
                    return false;
                }
                return extractAuthority(referer) == host;
            }

            return true;
        }
        static bool isAuthRequired() {
            if (!isPortalAuthActive()) {
                return false;
            }
            // Always keep initial AP captive-portal WiFi setup accessible
            if (WiFi.status() != WL_CONNECTED) {
                return false;
            }
            return true;
        }

        static bool isApiKeyAllowedUri(const String &uri) {
            return uri == "/button" || uri == "/widget" || uri == "/lock" ||
                   uri == "/controls/state.json" ||
                   uri == "/diagnostics.json" || uri == "/diagnostics/reboots/clear" || uri == "/logs.txt" ||
                   uri == "/logs/level" || uri == "/logs/clear" ||
                   uri == "/auth/status" || uri == "/notify" || uri == "/brightness" || uri == "/sleep";
        }

        static bool equalsConstantTime(const String &a, const std::string &b) {
            if (a.length() != b.size() || b.empty()) {
                return false;
            }
            uint8_t diff = 0;
            for (size_t i = 0; i < b.size(); i++) {
                diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
            }
            return diff == 0;
        }

        static bool isAuthorized(WebServer &server, const String &requestUri) {
            if (!isAuthRequired()) {
                return true;
            }
            if (!s_portalApiKey.empty() && isApiKeyAllowedUri(requestUri) && server.hasHeader("X-API-Key")) {
                if (equalsConstantTime(server.header("X-API-Key"), s_portalApiKey)) {
                    return true;
                }
                return false;
            }
            const char *user = s_portalUser.empty() ? "admin" : s_portalUser.c_str();
            return server.authenticate(user, s_portalPass.c_str());
        }
    };
} // namespace

void MainHelper::setupWebPortalEndpoints() {
    // Collect auth & CSRF validation headers and install middleware BEFORE any routes
    // (protects both WiFiManager's built-in pages and all custom Info Orbs endpoints)
    static const char *kCollectHeaders[] = {"X-API-Key", "Origin", "Referer", "Host", "Content-Type", "Sec-Fetch-Site"};
    s_wifiManager->server->collectHeaders(kCollectHeaders, sizeof(kCollectHeaders) / sizeof(kCollectHeaders[0]));
    s_wifiManager->server->addHandler(new PortalAuthHandler());

    // To simulate button presses call e.g. http://<ip>/button?name=right&state=short
    s_wifiManager->server->on("/param", HTTP_GET, [] {
        static_cast<OrbsWiFiManager *>(s_wifiManager)->handleParamChunked();
    });
    s_wifiManager->server->on("/param.css", HTTP_GET, [] {
        s_wifiManager->server->sendHeader("Cache-Control", "public, max-age=3600");
        sendProgmemSafe("text/css", WEB_CSS_PARAM);
    });
    s_wifiManager->server->on("/param.js", HTTP_GET, [] {
        s_wifiManager->server->sendHeader("Cache-Control", "public, max-age=3600");
        sendProgmemSafe("application/javascript", WEB_JS_PARAM);
    });
    s_wifiManager->server->on("/manifest.json", HTTP_GET, [] {
        s_wifiManager->server->sendHeader("Cache-Control", "public, max-age=86400");
        s_wifiManager->server->send_P(200, "application/manifest+json", WEB_PWA_MANIFEST);
    });
    s_wifiManager->server->on("/icon.svg", HTTP_GET, [] {
        s_wifiManager->server->sendHeader("Cache-Control", "public, max-age=86400");
        s_wifiManager->server->send_P(200, "image/svg+xml", WEB_PWA_ICON_SVG);
    });
    s_wifiManager->server->on("/auth/status", HTTP_GET, [] {
        String json = String("{\"enabled\":") + (isPortalAuthActive() ? "true" : "false") +
                      ",\"api_key_configured\":" + (!s_portalApiKey.empty() ? "true" : "false") + "}";
        s_wifiManager->server->send(200, "application/json", json);
    });
    s_wifiManager->server->on("/splash/status", HTTP_GET, [] {
        uint8_t mask = 0;
        for (int i = 0; i < NUM_SCREENS; i++) {
            if (LittleFS.exists("/splash/" + String(i) + ".jpg")) {
                mask |= (1U << i);
            }
        }
        s_wifiManager->server->send(200, "application/json", "{\"mask\":" + String(mask) + "}");
    });
    s_wifiManager->server->on("/boot/preview", HTTP_POST, [] {
        int savedMode = s_bootMode;
        int savedDur = s_bootDuration;
        std::string savedText = s_welcomeText;
        if (s_wifiManager->server->hasArg("mode")) {
            s_bootMode = s_wifiManager->server->arg("mode").toInt();
        }
        if (s_wifiManager->server->hasArg("duration")) {
            s_bootDuration = s_wifiManager->server->arg("duration").toInt();
        }
        if (s_wifiManager->server->hasArg("text")) {
            s_welcomeText = s_wifiManager->server->arg("text").c_str();
        }
        unsigned long holdMs = static_cast<unsigned long>(constrain(s_bootDuration, 2, 10)) * 1000UL;
        s_wifiManager->server->send(200, "application/json", "{\"ok\":true}");
        showWelcome();
        s_bootMode = savedMode;
        s_bootDuration = savedDur;
        s_welcomeText = savedText;
        unsigned long start = millis();
        while (millis() - start < holdMs) {
            watchdogReset();
            if (digitalRead(BUTTON_LEFT_PIN) == Button::PRESSED_LEVEL ||
                digitalRead(BUTTON_MIDDLE_PIN) == Button::PRESSED_LEVEL ||
                digitalRead(BUTTON_RIGHT_PIN) == Button::PRESSED_LEVEL) {
                break;
            }
            delay(25);
        }
        if (s_screenManager) {
            s_screenManager->clearAllScreens();
        }
        if (s_widgetSet) {
            s_widgetSet->drawCurrent(true);
        }
    });
    s_wifiManager->server->on("/logout", HTTP_GET, [] {
        s_wifiManager->server->requestAuthentication(BASIC_AUTH, "Info Orbs", "Logged out");
    });
    s_wifiManager->server->on("/button", HTTP_POST, handleEndpointButton);
    s_wifiManager->server->on("/buttons", HTTP_GET, handleEndpointButtons);
    s_wifiManager->server->on("/controls/state.json", HTTP_GET, [] {
        JsonDocument doc;
        Widget *cur = s_widgetSet ? s_widgetSet->getCurrent() : nullptr;
        doc["active_widget"] = cur ? cur->getName() : String("None");
        doc["widget_locked"] = s_widgetLocked;
        doc["auto_cycle"] = s_widgetAutoCycle;
        doc["brightness"] = s_screenManager ? s_screenManager->getBrightness() : static_cast<uint8_t>(constrain(s_tftBrightness, 0, 255));
        doc["sleeping"] = s_displaySleeping;
        fillButtonLabels(doc["buttons"].to<JsonObject>(), cur);
        String out;
        serializeJson(doc, out);
        s_wifiManager->server->send(200, "application/json", out);
    });
    s_wifiManager->server->on("/widget", HTTP_POST, handleEndpointWidget);
    s_wifiManager->server->on("/lock", HTTP_POST, handleEndpointLock);
    s_wifiManager->server->on("/brightness", HTTP_POST, handleEndpointBrightness);
    s_wifiManager->server->on("/sleep", HTTP_POST, handleEndpointSleep);
    s_wifiManager->server->on("/diagnostics", HTTP_GET, handleEndpointStatus);
    s_wifiManager->server->on("/diagnostics.json", HTTP_GET, handleEndpointStatusJson);
    s_wifiManager->server->on("/diagnostics/reboots/clear", HTTP_POST, handleEndpointRebootsClear);
    s_wifiManager->server->on("/logs", HTTP_GET, handleEndpointLogs);
    s_wifiManager->server->on("/logs.txt", HTTP_GET, handleEndpointLogsRaw);
    s_wifiManager->server->on("/logs/clear", HTTP_POST, handleEndpointLogsClear);
    s_wifiManager->server->on("/logs/level", HTTP_POST, handleEndpointLogsLevel);
    s_wifiManager->server->on("/stocks/validate", HTTP_POST, handleEndpointStockValidate);
    s_wifiManager->server->on("/backup", HTTP_GET, handleEndpointBackup);
    s_wifiManager->server->on("/backup/export", HTTP_GET, handleEndpointBackupExport);
    s_wifiManager->server->on("/backup/import", HTTP_POST, handleEndpointBackupImport);
    s_wifiManager->server->on("/profiles", HTTP_GET, handleEndpointProfilesList);
    s_wifiManager->server->on("/profiles/save", HTTP_POST, handleEndpointProfilesSave);
    s_wifiManager->server->on("/profiles/load", HTTP_POST, handleEndpointProfilesLoad);
    s_wifiManager->server->on("/profiles/delete", HTTP_POST, handleEndpointProfilesDelete);
    s_wifiManager->server->on("/profiles/download", HTTP_GET, handleEndpointProfilesDownload);
    s_wifiManager->server->on("/browse", HTTP_GET, handleEndpointListFiles);
    s_wifiManager->server->on("/download", HTTP_GET, handleEndpointDownloadFile);
    s_wifiManager->server->on("/fetchFromUrl", HTTP_POST, handleEndpointFetchFilesFromURL);
    s_wifiManager->server->on(
        "/upload", HTTP_POST, [] { s_wifiManager->server->send(200, "text/html", "<h2>File uploaded successfully!</h2><a href='/browse?dir=" + escapeHtml(normalizeDir(s_wifiManager->server->arg("dir"))) + "'>Back to file list</a>"); }, handleEndpointUploadFile);
    s_wifiManager->server->on("/delete", HTTP_POST, handleEndpointDeleteFile);
}

bool MainHelper::hasCustomSplash() {
    return s_customSplashActive;
}

unsigned long MainHelper::getWelcomeStartMs() {
    return s_welcomeStartMs;
}

unsigned long MainHelper::getBootDurationMs() {
    return static_cast<unsigned long>(constrain(s_bootDuration, 0, 30)) * 1000UL;
}

void MainHelper::showWelcome() {
    s_welcomeStartMs = millis();
    s_customSplashActive = false;
    s_screenManager->fillAllScreens(TFT_BLACK);

    if (s_bootMode == 1) {
        s_customSplashActive = !s_bootShowStatus;
        Log.infoln("Displaying custom boot screen (showStatus=%s, duration=%ds)", s_bootShowStatus ? "true" : "false", s_bootDuration);

        // Parse per-orb text separated by '|'
        String orbText[NUM_SCREENS];
        String raw = String(s_welcomeText.c_str());
        int start = 0;
        for (int orb = 0; orb < NUM_SCREENS && start <= static_cast<int>(raw.length()); orb++) {
            int sep = raw.indexOf('|', start);
            String part = (sep == -1) ? raw.substring(start) : raw.substring(start, sep);
            part.trim();
            orbText[orb] = part;
            if (sep == -1) {
                break;
            }
            start = sep + 1;
        }

        s_screenManager->setFont(DEFAULT_FONT);
        s_screenManager->setFontColor(TFT_WHITE, TFT_BLACK);
        for (int i = 0; i < NUM_SCREENS; i++) {
            String path = "/splash/" + String(i) + ".jpg";
            if (LittleFS.exists(path)) {
                s_screenManager->selectScreen(i);
                s_screenManager->drawFsJpg(0, 0, path.c_str());
            } else if (!orbText[i].isEmpty()) {
                s_screenManager->selectScreen(i);
                s_screenManager->drawFittedString(orbText[i], ScreenCenterX, ScreenCenterY, 196, 38, Align::MiddleCenter);
            }
        }
        s_screenManager->reset();
        return;
    }

    // Default welcome screen
    s_screenManager->setFont(DEFAULT_FONT);
    s_screenManager->setFontColor(TFT_WHITE, TFT_BLACK);
    s_screenManager->selectScreen(0);
    s_screenManager->drawCentreString(i18n(t_welcome), ScreenCenterX, ScreenCenterY, 29);
    if (strcmp(GIT_BRANCH, "main") != 0 && strcmp(GIT_BRANCH, "unknown") != 0 && strcmp(GIT_BRANCH, "HEAD") != 0) {
        s_screenManager->setFontColor(TFT_RED);
        s_screenManager->drawCentreString(GIT_BRANCH, ScreenCenterX, ScreenCenterY - 40, 15);
        s_screenManager->drawCentreString(GIT_COMMIT_ID, ScreenCenterX, ScreenCenterY + 40, 15);
        s_screenManager->setFontColor(TFT_WHITE);
    }

    s_screenManager->selectScreen(1);
    s_screenManager->drawCentreString(i18n(t_infoOrbs), ScreenCenterX, ScreenCenterY - 20, 29);
    s_screenManager->setFontColor(TFT_RED);
    // VERSION is defined in MainHelper.h
    const auto version = String(i18n(t_version)) + " " + String(VERSION);
    s_screenManager->drawCentreString(version, ScreenCenterX, ScreenCenterY + 30, 16);

    s_screenManager->selectScreen(2);
    s_screenManager->drawJpg(0, 0, logo_start, logo_end - logo_start);
    s_screenManager->reset();
}

void MainHelper::resetCycleTimer() {
    s_widgetCycleDelayPrev = millis();
}

static bool computeOfflineSunMinutes(
    int year, int month, int day,
    double latDeg, double lonDeg, int tzOffsetSec,
    int &outSunriseMin, int &outSunsetMin) {
    if (year < 2020 || month < 1 || month > 12 || day < 1 || day > 31) {
        return false;
    }
    if (latDeg < -89.0 || latDeg > 89.0 || lonDeg < -180.0 || lonDeg > 180.0) {
        return false;
    }
    static const uint16_t kMonthStartDoy[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    bool isLeap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
    int doy = kMonthStartDoy[month - 1] + day + ((isLeap && month > 2) ? 1 : 0);

    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDegToRad = kPi / 180.0;
    constexpr double kRadToDeg = 180.0 / kPi;
    double gamma = (2.0 * kPi / (isLeap ? 366.0 : 365.0)) * (doy - 1);

    double eqTime = 229.18 * (0.000075 + 0.001868 * cos(gamma) - 0.032077 * sin(gamma) -
                              0.014615 * cos(2.0 * gamma) - 0.040849 * sin(2.0 * gamma));
    double decl = 0.006918 - 0.399912 * cos(gamma) + 0.070257 * sin(gamma) -
                  0.006758 * cos(2.0 * gamma) + 0.000907 * sin(2.0 * gamma) -
                  0.002697 * cos(3.0 * gamma) + 0.00148 * sin(3.0 * gamma);

    double latRad = latDeg * kDegToRad;
    double cosHa = (cos(90.833 * kDegToRad) / (cos(latRad) * cos(decl))) - (tan(latRad) * tan(decl));
    if (cosHa > 1.0 || cosHa < -1.0) {
        return false;
    }
    double haDeg = acos(cosHa) * kRadToDeg;
    double tzHours = static_cast<double>(tzOffsetSec) / 3600.0;
    double solarNoon = 720.0 - 4.0 * lonDeg - eqTime + tzHours * 60.0;

    auto wrapMin = [](double m) -> int {
        int v = static_cast<int>(lround(m)) % 1440;
        return (v < 0) ? (v + 1440) : v;
    };
    outSunriseMin = wrapMin(solarNoon - 4.0 * haDeg);
    outSunsetMin = wrapMin(solarNoon + 4.0 * haDeg);
    return true;
}

static bool parseCoord(const std::string &s, double &outVal) {
    if (s.empty()) {
        return false;
    }
    char *endPtr = nullptr;
    double v = strtod(s.c_str(), &endPtr);
    if (endPtr == s.c_str()) {
        return false;
    }
    while (*endPtr == ' ' || *endPtr == '\t') {
        endPtr++;
    }
    if (*endPtr != '\0') {
        return false;
    }
    outVal = v;
    return true;
}

static void resolveNightWindow(
    int &outStartMin,
    int &outEndMin,
    int &outSunriseMin,
    int &outSunsetMin,
    const char *&outSource) {
    outStartMin = parseTimeToMinutes(s_dimStartTime, DIM_START_HOUR);
    outEndMin = parseTimeToMinutes(s_dimEndTime, DIM_END_HOUR);
    outSunriseMin = -1;
    outSunsetMin = -1;
    outSource = "fixed";

    GlobalTime *gt = GlobalTime::getInstance();
    int tzOffset = gt ? gt->getTimeZoneOffset() : 0;

    // Resolve local sunrise/sunset minutes (prefer live Weather feed, else offline NOAA math from lat/lon)
    bool haveSun = false;
    if (s_sunRiseUtc > 0 && s_sunSetUtc > s_sunRiseUtc && gt && gt->getUnixEpoch() > 0) {
        auto utcToLocalMin = [tzOffset](time_t utc) -> int {
            long localSec = static_cast<long>(utc) + static_cast<long>(tzOffset);
            long secOfDay = localSec % 86400L;
            if (secOfDay < 0) {
                secOfDay += 86400L;
            }
            return static_cast<int>(secOfDay / 60L);
        };
        outSunriseMin = utcToLocalMin(s_sunRiseUtc);
        outSunsetMin = utcToLocalMin(s_sunSetUtc);
        haveSun = true;
        if (s_nightSchedule == 1) {
            outSource = "weather_sun";
        }
    } else if (gt && gt->getUnixEpoch() > 0) {
        double lat = 0.0, lon = 0.0;
        if (parseCoord(s_nightLat, lat) && parseCoord(s_nightLon, lon) &&
            computeOfflineSunMinutes(gt->getYear(), gt->getMonth(), gt->getDay(), lat, lon, tzOffset, outSunriseMin, outSunsetMin)) {
            haveSun = true;
            if (s_nightSchedule == 1) {
                outSource = "offline_sun";
            }
        }
    }

    if (s_nightSchedule == 1 && haveSun) {
        int offset = constrain(s_nightSunOffset, -120, 120);
        auto wrapMin = [](int m) -> int {
            int v = m % 1440;
            return (v < 0) ? (v + 1440) : v;
        };
        outStartMin = wrapMin(outSunsetMin + offset);
        outEndMin = wrapMin(outSunriseMin - offset);
    } else if (s_nightSchedule == 1) {
        outSource = "fixed_fallback";
    }
}

void MainHelper::setSunTimes(time_t sunriseUtc, time_t sunsetUtc) {
    if (sunriseUtc <= 0 || sunsetUtc <= sunriseUtc) {
        return;
    }
    bool changed = (s_sunRiseUtc != sunriseUtc || s_sunSetUtc != sunsetUtc);
    s_sunRiseUtc = sunriseUtc;
    s_sunSetUtc = sunsetUtc;
    if (changed) {
        int startMin = 0, endMin = 0, riseMin = -1, setMin = -1;
        const char *src = "fixed";
        resolveNightWindow(startMin, endMin, riseMin, setMin, src);
        if (riseMin >= 0 && setMin >= 0) {
            Log.infoln("Sun times synced: sunrise=%s, sunset=%s (night=%s..%s, src=%s)",
                       formatHourMinute(riseMin / 60, riseMin % 60).c_str(),
                       formatHourMinute(setMin / 60, setMin % 60).c_str(),
                       formatHourMinute(startMin / 60, startMin % 60).c_str(),
                       formatHourMinute(endMin / 60, endMin % 60).c_str(),
                       src);
        }
        GlobalTime *gt = GlobalTime::getInstance();
        if (s_nightSchedule == 1 && s_nightMode && gt && gt->getUnixEpoch() > 0 && s_screenManager) {
            updateBrightnessByTime(gt->getHour24(), gt->getMinute());
        }
    }
}

void MainHelper::updateBrightnessByTime(uint8_t hour24, uint8_t minute) {
    uint8_t normalBrightness = static_cast<uint8_t>(constrain(s_tftBrightness, 0, 255));
    uint8_t dimBrightness = static_cast<uint8_t>(constrain(s_dimBrightness, 0, 255));
    uint8_t newBrightness = normalBrightness;

    bool inNight = false;
    int startMin = 0, endMin = 0, riseMin = -1, setMin = -1;
    const char *src = "fixed";
    resolveNightWindow(startMin, endMin, riseMin, setMin, src);
    if (s_nightMode && startMin != endMin) {
        int nowMin = static_cast<int>(hour24) * 60 + static_cast<int>(minute);
        if (startMin < endMin) {
            // Normal case: the range does not cross midnight
            inNight = (nowMin >= startMin && nowMin < endMin);
        } else {
            // Case where the range crosses midnight
            inNight = (nowMin >= startMin || nowMin < endMin);
        }
        newBrightness = inNight ? dimBrightness : normalBrightness;
    }
    bool wasInNight = s_isInNightMode;
    s_isInNightMode = inNight;

    bool brightnessChanged = s_screenManager->setBrightness(newBrightness);
    bool widgetSwitched = false;

    if (s_widgetSet && s_widgetSet->getCount() > 0) {
        if (!wasInNight && inNight && s_nightPauseCycle && s_nightWidget > 0) {
            uint8_t targetIdx = static_cast<uint8_t>(s_nightWidget - 1);
            if (targetIdx < s_widgetSet->getCount()) {
                s_preNightWidgetIndex = s_widgetSet->getCurrentIndex();
                if (s_widgetSet->getCurrentIndex() != targetIdx) {
                    Log.infoln("Entering night mode -> switching to widget: %s", s_widgetSet->getNameAt(targetIdx).c_str());
                    s_widgetSet->select(targetIdx);
                    widgetSwitched = true;
                }
            }
        } else if (wasInNight && !inNight && s_preNightWidgetIndex >= 0) {
            uint8_t restoreIdx = static_cast<uint8_t>(s_preNightWidgetIndex);
            s_preNightWidgetIndex = -1;
            s_widgetCycleDelayPrev = millis();
            if (restoreIdx < s_widgetSet->getCount() && s_widgetSet->getCurrentIndex() != restoreIdx) {
                Log.infoln("Exiting night mode -> restoring widget: %s", s_widgetSet->getNameAt(restoreIdx).c_str());
                s_widgetSet->select(restoreIdx);
                widgetSwitched = true;
            }
        }
    }

    if (brightnessChanged && !widgetSwitched && !s_hudActive && !s_displaySleeping) {
        // Defer full redraw to loop()'s drawTlsMutex-guarded drawCurrent() so sunrise/sunset
        // brightness transitions never overlap a Core 0 TLS handshake and wedge font loading.
        if (s_widgetSet) {
            s_widgetSet->setClearScreensOnDrawCurrent();
            if (Widget *cur = s_widgetSet->getCurrent()) {
                cur->requestDraw();
            }
        }
    }
}

void MainHelper::restartIfNecessary() {
    if (s_configManager->requiresRestart()) {
        uint32_t start = millis();
        while (millis() - start < 1000) {
            // Answer webportal requests for a short time before restarting
            // to avoid a browser timeout
            s_wifiManager->process();
        }
        Log.noticeln("Restarting ESP now");
        ESP.restart();
    }
}

void MainHelper::setCrashBreadcrumb(const char *op, uint8_t core) {
    if (!op) {
        return;
    }
    char *dst = (core == 0) ? s_rtcTelemetry.lastOp0 : s_rtcTelemetry.lastOp1;
    const size_t dstLen = (core == 0) ? sizeof(s_rtcTelemetry.lastOp0) : sizeof(s_rtcTelemetry.lastOp1);
    memset(dst, 0, dstLen);
    strncpy(dst, op, dstLen - 1);
    s_rtcTelemetry.magic = RTC_TELEM_MAGIC;
    s_rtcTelemetry.checksum = computeRtcChecksum(s_rtcTelemetry);
}

void MainHelper::checkWiFiHealth() {
    static unsigned long s_lastCheckMs = 0;
    static unsigned long s_disconnectedSinceMs = 0;
    unsigned long now = millis();
    if (now - s_lastCheckMs < 15000UL) {
        return;
    }
    s_lastCheckMs = now;

    if (WiFi.status() == WL_CONNECTED) {
        if (s_disconnectedSinceMs != 0) {
            Log.noticeln("WiFi recovered (IP=%s, rssi=%d)", WiFi.localIP().toString().c_str(), WiFi.RSSI());
            WiFi.setSleep(false);
            s_disconnectedSinceMs = 0;
        }
        return;
    }

    if (s_disconnectedSinceMs == 0) {
        s_disconnectedSinceMs = now;
        Log.warningln("WiFi disconnected (status=%d), attempting reconnect...", static_cast<int>(WiFi.status()));
        WiFi.reconnect();
    } else if (now - s_disconnectedSinceMs >= 45000UL) {
        Log.warningln("WiFi still disconnected (%l s), cycling STA reconnect...", (now - s_disconnectedSinceMs) / 1000UL);
        WiFi.disconnect(false);
        delay(50);
        WiFi.reconnect();
        s_disconnectedSinceMs = now;
    }
}

void MainHelper::updateRebootTelemetry() {
    if (!s_rebootHistoryEnabled) {
        return;
    }
    unsigned long now = millis();
    if (now - s_lastTelemetryUpdateMs < 1000UL) {
        return;
    }
    s_lastTelemetryUpdateMs = now;
    s_rtcTelemetry.magic = RTC_TELEM_MAGIC;
    s_rtcTelemetry.uptimeSec = now / 1000UL;
    s_rtcTelemetry.freeHeap = Utils::getDramFree();
    s_rtcTelemetry.minFreeHeap = Utils::getDramMinFree();
    s_rtcTelemetry.largestBlock = Utils::getDramMaxBlock();
    GlobalTime *gt = GlobalTime::getInstance();
    if (gt && gt->getUnixEpoch() > 0) {
        s_rtcTelemetry.lastEpoch = static_cast<int64_t>(gt->getUnixEpoch());
    }
    Widget *cur = s_widgetSet ? s_widgetSet->getCurrent() : nullptr;
    String wName = cur ? cur->getName() : String("None");
    memset(s_rtcTelemetry.activeWidget, 0, sizeof(s_rtcTelemetry.activeWidget));
    strncpy(s_rtcTelemetry.activeWidget, wName.c_str(), sizeof(s_rtcTelemetry.activeWidget) - 1);
    s_rtcTelemetry.checksum = computeRtcChecksum(s_rtcTelemetry);
}

void MainHelper::setupLittleFS() {
    LittleFSHelper::begin();
    recordBootHistory();
#ifdef LITTLEFS_DEBUG
    LittleFSHelper::listFilesRecursively("/");
#endif
}

void MainHelper::watchdogInit() {
    Log.noticeln("Initializing watchdog timer to %d seconds... ", WDT_TIMEOUT);
    // Initialize the watchdog timer for the main task
    if (esp_task_wdt_init(WDT_TIMEOUT, true) == ESP_OK) {
        Log.noticeln("done!");
        // Add the main task to the watchdog
        if (esp_task_wdt_add(nullptr) == ESP_OK) {
            Log.noticeln("Main task added to watchdog.");
        } else {
            Log.errorln("Failed to add main task to watchdog.");
        }
    } else {
        Log.errorln("failed!");
    }
}

void MainHelper::watchdogReset() {
    esp_task_wdt_reset();
}

void MainHelper::printPrefix(Print *_logOutput, int logLevel) {
    char timestamp[20];
#ifdef LOG_NTP_TIME
    time_t now_s = GlobalTime::getUnixEpochIfAvailable(); // local time or zero
#else
    time_t now_s = 0;
#endif
    if (now_s == 0) {
        unsigned long now_ms = millis(); // Fall back to hardware time if we don't have a valid time yet
        now_s = now_ms / 1000;
        snprintf(timestamp, sizeof(timestamp), "%02d:%02d:%02d.%03lu ", hour(now_s), minute(now_s), second(now_s), now_ms % 1000UL);
    } else {
        snprintf(timestamp, sizeof(timestamp), "%02d:%02d:%02d ", hour(now_s), minute(now_s), second(now_s));
    }
    _logOutput->print(timestamp);
}

void MainHelper::eraseNVSAndRestart() {
    Log.noticeln("Erasing NVS and restarting ESP...");
    nvs_flash_erase();
    nvs_flash_init();
    Log.noticeln("Restarting ESP after NVS erase");
    ESP.restart();
}
