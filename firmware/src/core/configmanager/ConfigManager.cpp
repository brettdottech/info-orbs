#include "ConfigManager.h"

#include "Button.h"
#include "Utils.h"
#include "config_helper.h"
#include "nvs_flash.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>

ConfigManager *ConfigManager::s_instance = nullptr;

// Assign pseudo parameters for /param
static WiFiManagerParameter s_scriptBlock(WEBPORTAL_PARAM_SCRIPT);
static WiFiManagerParameter s_styleBlock(WEBPORTAL_PARAM_STYLE);
static WiFiManagerParameter s_pageStart(WEBPORTAL_PARAM_PAGE_START);
static WiFiManagerParameter s_pageEnd(WEBPORTAL_PARAM_PAGE_END);
static WiFiManagerParameter s_fieldsetStart(WEBPORTAL_PARAM_FIELDSET_START);
static WiFiManagerParameter s_fieldsetEnd(WEBPORTAL_PARAM_FIELDSET_END);
static WiFiManagerParameter s_legendStart(WEBPORTAL_PARAM_LEGEND_START);
static WiFiManagerParameter s_legendEnd(WEBPORTAL_PARAM_LEGEND_END);
static WiFiManagerParameter s_divStartNonString(WEBPORTAL_PARAM_DIV_START);
static WiFiManagerParameter s_divStartNonStringRestart(WEBPORTAL_PARAM_DIV_START_RESTART);
static WiFiManagerParameter s_divStartString(WEBPORTAL_PARAM_DIV_STRING_START);
static WiFiManagerParameter s_divStartStringRestart(WEBPORTAL_PARAM_DIV_STRING_START_RESTART);
static WiFiManagerParameter s_divEnd(WEBPORTAL_PARAM_DIV_END);
static WiFiManagerParameter s_toggleAdvanced(WEBPORTAL_PARAM_TOGGLE_ADVANCED);
static WiFiManagerParameter s_spanAdvancedStart(WEBPORTAL_PARAM_SPAN_ADVANCED_START);
static WiFiManagerParameter s_spanEnd(WEBPORTAL_PARAM_SPAN_END);

ConfigManager::ConfigManager(WiFiManager &wm) : m_wm(wm) {
    Log.infoln("Constructing ConfigManager");
    if (!m_preferences.begin("config", false)) {
        Log.warningln("Failed to initialize NVS in ConfigManager... erasing NVS");
        nvs_flash_erase();
        Log.infoln("...initializing NVS");
        nvs_flash_init();
        Log.infoln("Retrying to init preferences...");
        if (!m_preferences.begin("config", false)) {
            Log.warningln("...it didn't work. Giving up.");
        } else {
            Log.infoln("...it worked!");
        }
    } else {
        Log.infoln("NVS initialized successfully in ConfigManager");
        // Init pinMode for middle button (even if the buttons are not setup yet)
        pinMode(BUTTON_MIDDLE_PIN, BUTTON_MODE);
        if (digitalRead(BUTTON_MIDDLE_PIN) == Button::PRESSED_LEVEL) {
            Log.infoln("Middle button pressed -> Clearing preferences...");
            m_preferences.clear();
            Log.infoln("...done");
        }
    }
    Log.infoln("ConfigManager initialized");
    s_instance = this;
}

ConfigManager::~ConfigManager() {
    for (auto &param : m_parameters) {
        if (param.type == ParamType::ComboBox) {
            delete static_cast<ComboBoxParameter *>(param.parameter);
        } else {
            delete param.parameter;
        }
    }
    for (auto *legend : m_legendParameters) {
        delete legend;
    }
    m_preferences.end();
}

ConfigManager *ConfigManager::getInstance() {
    if (s_instance == nullptr) {
        Log.errorln("ConfigManager.getInstance(): not initialized");
    }
    return s_instance;
}

void ConfigManager::setupWebPortal() {
    // Setup custom styles for params
    m_wm.addParameter(&s_styleBlock);
    m_wm.addParameter(&s_pageStart);
    std::string lastSection;
    bool advancedOpen = false;
    for (auto &param : m_parameters) {
#ifdef CM_DEBUG
        Log.traceln("Adding WebPortal parameter: %s, %s", param.section, param.variableName);
#endif
        if (lastSection != param.section) {
            Log.infoln("New config section: %s", param.section);
            if (advancedOpen) {
                // close advanced params span
                m_wm.addParameter(&s_spanEnd);
                advancedOpen = false;
            }
            if (!lastSection.empty()) {
                // close previous section
                m_wm.addParameter(&s_fieldsetEnd);
            }
            m_wm.addParameter(&s_fieldsetStart);
            WiFiManagerParameter *legend = new WiFiManagerParameter(param.section);
            m_legendParameters.push_back(legend);
            m_wm.addParameter(&s_legendStart);
            m_wm.addParameter(legend);
            m_wm.addParameter(&s_legendEnd);
            lastSection = param.section;
        }
        if (param.advanced && !advancedOpen) {
            // add advanced toggle
            m_wm.addParameter(&s_toggleAdvanced);
            m_wm.addParameter(&s_spanAdvancedStart);
            advancedOpen = true;
        } else if (!param.advanced && advancedOpen) {
            // close advanced params span before emitting a non-advanced param
            m_wm.addParameter(&s_spanEnd);
            advancedOpen = false;
        }
        // different divs for StringParameter and the rest, StringParameter should be in two lines, the rest in one
        if (param.type == ParamType::String) {
            m_wm.addParameter(param.requiresRestart ? &s_divStartStringRestart : &s_divStartString);
        } else {
            m_wm.addParameter(param.requiresRestart ? &s_divStartNonStringRestart : &s_divStartNonString);
        }
        m_wm.addParameter(param.parameter);
        m_wm.addParameter(&s_divEnd);
    }
    if (!lastSection.empty()) {
        // At least one section was created (should always be true...)
        if (advancedOpen) {
            // close advanced params span
            m_wm.addParameter(&s_spanEnd);
        }
        // close section
        m_wm.addParameter(&s_fieldsetEnd);
    }
    // Add Javascript
    m_wm.addParameter(&s_scriptBlock);
    m_wm.addParameter(&s_pageEnd);

    m_wm.setSaveParamsCallback([this]() {
        if (!m_wm.server) {
            Log.warningln("WebPortal server not available when saving params.");
            return;
        }
        if (m_wm.server->method() != HTTP_POST) {
            Log.warningln("Rejected non-POST /paramsave request.");
            return;
        }
        int count = m_wm.server->args();
#ifdef CM_DEBUG
        Log.traceln("Variables saved in WebPortal");
        for (int i = 0; i < count; i++) {
            Log.traceln("Arg %d: %s = %s", i, m_wm.server->argName(i).c_str(), m_wm.server->arg(i).c_str());
        }
#endif
        if (count > 0) {
            bool restartNeeded = saveAllConfigs();
            Log.infoln("%d config values processed (restart=%s).", count, restartNeeded ? "yes" : "no");
            if (restartNeeded) {
                m_requiresRestart = true;
            }
        } else {
            Log.infoln("No config values to save found. Skipping.");
        }
    });
}

bool ConfigManager::saveAllConfigs() {
    bool restartRequired = false;
    for (auto &param : m_parameters) {
        bool changed = param.saveCallback(); // Save variables to preferences
        if (changed) {
            triggerChangeCallbacks(param.section, param.variableName); // Notify listeners
            if (param.requiresRestart) {
                restartRequired = true;
            }
        }
    }
    return restartRequired;
}

void ConfigManager::setLiveUpdatable(const char *section, const char *varName) {
    for (auto &param : m_parameters) {
        if (strcmp(param.section, section) == 0 && strcmp(param.variableName, varName) == 0) {
            param.requiresRestart = false;
        }
    }
}

std::string ConfigManager::makeKey(const char *section, const char *varName) {
    return std::string(section).append("_").append(varName);
}

void ConfigManager::triggerChangeCallbacks(const char *section, const char *varName) {
#ifdef CM_DEBUG
    Log.traceln("triggerChangeCallbacks, c=%s, v=%s", section, varName);
#endif
    std::string key = makeKey(section, varName);
    if (varName[0] != '\0' && m_changeCallbacks.count(key)) {
        for (const auto &callback : m_changeCallbacks[key]) {
            callback(section, varName);
        }
    }
    if (m_changeCallbacks.count(section)) {
        for (const auto &callback : m_changeCallbacks[section]) {
            callback(section, varName);
        }
    }
}

template <typename T, typename ParameterType, typename... Args>
void ConfigManager::addConfig(ParamType paramType, const char *section, const char *varName, T *var, const char *description, int length, bool advanced,
                              std::function<void(T &)> loadFromPreferences, std::function<void(ParameterType *, T &)> setParameterValue, std::function<void(T &)> saveToPreferences,
                              Args... args) {

    // Load value from preferences
    loadFromPreferences(*var);

#ifdef CM_DEBUG
    Log.traceln("%s loaded", varName);
#endif

    // Create parameter with additional arguments if needed
    ParameterType *param = new ParameterType(varName, description, args..., *var, length);

    auto saveLambda = [this, section, varName, var, param, setParameterValue, saveToPreferences]() -> bool {
        T previousValue = *var;
        // Set parameter value
        setParameterValue(param, *var);
        bool changed = (*var != previousValue);
        // Save to preferences
        if (changed) {
            saveToPreferences(*var);
#ifdef CM_DEBUG
            Log.traceln("%s saved (changed)", varName);
#endif
        }
        return changed;
    };

    Parameter entry{param, paramType, section, varName, advanced, static_cast<void *>(var), true, saveLambda};
    auto insertPos = m_parameters.end();
    bool inSection = false;
    for (auto it = m_parameters.begin(); it != m_parameters.end(); ++it) {
        if (strcmp(it->section, section) == 0) {
            inSection = true;
            if (!advanced && it->advanced) {
                insertPos = it;
                break;
            }
            insertPos = it + 1;
        } else if (inSection) {
            break;
        }
    }
    m_parameters.insert(insertPos, std::move(entry));
}

void ConfigManager::addConfigString(const char *section, const char *varName, std::string *var, const size_t length, const char *description, const bool advanced) {
    addConfig<std::string, StringParameter>(
        ParamType::String, section, varName, var, description, length, advanced,
        [this, varName](std::string &var) {
            if (m_preferences.isKey(varName)) {
                var = m_preferences.getString(varName, var.c_str()).c_str();
            }
        },
        [](StringParameter *param, std::string &var) { var = param->getValue(); },
        [this, varName](std::string &var) { m_preferences.putString(varName, var.c_str()); });
}

void ConfigManager::addConfigString(const char *section, const char *varName, std::string *var, const size_t length, Translation &description, const bool advanced) {
    addConfigString(section, varName, var, length, i18n(description), advanced);
}

void ConfigManager::addConfigInt(const char *section, const char *varName, int *var, const char *description, const bool advanced) {
    addConfig<int, IntParameter>(
        ParamType::Int, section, varName, var, description, 10, advanced,
        [this, varName](int &var) { var = m_preferences.getInt(varName, var); },
        [](IntParameter *param, int &var) { var = param->getValue(); },
        [this, varName](int &var) { m_preferences.putInt(varName, var); });
}

void ConfigManager::addConfigInt(const char *section, const char *varName, int *var, Translation &description, const bool advanced) {
    addConfigInt(section, varName, var, i18n(description), advanced);
}

void ConfigManager::addConfigBool(const char *section, const char *varName, bool *var, const char *description, const bool advanced) {
    addConfig<bool, BoolParameter>(
        ParamType::Bool, section, varName, var, description, 2, advanced,
        [this, varName](bool &var) { var = m_preferences.getBool(varName, var); },
        [this](BoolParameter *param, bool &var) { var = param->getValue(this->m_wm); },
        [this, varName](bool &var) { m_preferences.putBool(varName, var); });
}

void ConfigManager::addConfigBool(const char *section, const char *varName, bool *var, Translation &description, const bool advanced) {
    addConfigBool(section, varName, var, i18n(description), advanced);
}

void ConfigManager::addConfigFloat(const char *section, const char *varName, float *var, const char *description, const bool advanced) {
    addConfig<float, FloatParameter>(
        ParamType::Float, section, varName, var, description, 10, advanced,
        [this, varName](float &var) { var = m_preferences.getFloat(varName, var); },
        [](FloatParameter *param, float &var) { var = param->getValue(); },
        [this, varName](float &var) { m_preferences.putFloat(varName, var); });
}

void ConfigManager::addConfigFloat(const char *section, const char *varName, float *var, Translation &description, const bool advanced) {
    addConfigFloat(section, varName, var, i18n(description), advanced);
}

void ConfigManager::addConfigColor(const char *section, const char *varName, int *var, const char *description, const bool advanced) {
    addConfig<int, ColorParameter>(
        ParamType::Color, section, varName, var, description, 8, advanced,
        [this, varName](int &var) { var = m_preferences.getInt(varName, var); },
        [](ColorParameter *param, int &var) { var = param->getValue(); },
        [this, varName](int &var) { m_preferences.putInt(varName, var); });
}

void ConfigManager::addConfigColor(const char *section, const char *varName, int *var, Translation &description, const bool advanced) {
    addConfigColor(section, varName, var, i18n(description), advanced);
}

void ConfigManager::addConfigComboBox(const char *section, const char *varName, int *var, String options[], const int numOptions, const char *description, const bool advanced) {
    addConfig<int, ComboBoxParameter>(
        ParamType::ComboBox, section, varName, var, description, 0, advanced,
        [this, varName](int &var) { var = m_preferences.getInt(varName, var); },
        [this](ComboBoxParameter *param, int &var) { var = param->getValue(this->m_wm); },
        [this, varName](int &var) { m_preferences.putInt(varName, var); },
        options, // Pass options array
        numOptions // Pass number of options
    );
}

void ConfigManager::addConfigComboBox(const char *section, const char *varName, int *var, String options[], const int numOptions, Translation &description, const bool advanced) {
    addConfigComboBox(section, varName, var, options, numOptions, i18n(description), advanced);
}

std::string ConfigManager::getConfigString(const char *varName, const std::string &defaultValue) {
    if (!m_preferences.isKey(varName)) {
        return defaultValue;
    }
    return m_preferences.getString(varName, defaultValue.c_str()).c_str();
}

void ConfigManager::putConfigString(const char *varName, const std::string &value) {
    if (!varName) {
        return;
    }
    m_preferences.putString(varName, value.c_str());
}

void ConfigManager::putConfigInt(const char *varName, int value) {
    if (!varName) {
        return;
    }
    m_preferences.putInt(varName, value);
}

bool ConfigManager::getConfigBool(const char *varName, const bool defaultValue) {
    return m_preferences.getBool(varName, defaultValue);
}

int ConfigManager::getConfigInt(const char *varName, const int defaultValue) {
    return m_preferences.getInt(varName, defaultValue);
}

float ConfigManager::getConfigFloat(const char *varName, const float defaultValue) {
    return m_preferences.getFloat(varName, defaultValue);
}

void ConfigManager::addOnChangeCallback(
    const char *section, const char *varName, const std::function<void(const char *section, const char *varName)> &callback) {
    m_changeCallbacks[makeKey(section, varName)].push_back(callback);
}

void ConfigManager::addOnChangeCallback(
    const char *section, const std::function<void(const char *section, const char *varName)> &callback) {
    m_changeCallbacks[section].push_back(callback);
}

String ConfigManager::exportJson(bool excludeAuth) const {
    JsonDocument doc;
    doc["format"] = "info-orbs-config";
    doc["version"] = 1;
    JsonObject cfg = doc["config"].to<JsonObject>();

    for (const auto &param : m_parameters) {
        if (!param.variableName || !param.valuePtr) {
            continue;
        }
        if (excludeAuth && param.section && strcmp(param.section, "Auth") == 0) {
            continue;
        }
        switch (param.type) {
        case ParamType::String:
            cfg[param.variableName] = static_cast<const std::string *>(param.valuePtr)->c_str();
            break;
        case ParamType::Int:
        case ParamType::Color:
        case ParamType::ComboBox:
            cfg[param.variableName] = *static_cast<const int *>(param.valuePtr);
            break;
        case ParamType::Bool:
            cfg[param.variableName] = *static_cast<const bool *>(param.valuePtr);
            break;
        case ParamType::Float:
            cfg[param.variableName] = *static_cast<const float *>(param.valuePtr);
            break;
        }
    }

    String output;
    serializeJsonPretty(doc, output);
    return output;
}

bool ConfigManager::importJson(const String &json, int &appliedCount, String &errorMsg, bool excludeAuth) {
    appliedCount = 0;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        errorMsg = String("Invalid JSON: ") + err.c_str();
        return false;
    }

    JsonObjectConst cfg;
    if (doc["config"].is<JsonObjectConst>()) {
        cfg = doc["config"].as<JsonObjectConst>();
    } else if (doc.is<JsonObjectConst>()) {
        cfg = doc.as<JsonObjectConst>();
    } else {
        errorMsg = "JSON root must be an object";
        return false;
    }

    for (auto &param : m_parameters) {
        if (!param.variableName || !param.valuePtr) {
            continue;
        }
        if (excludeAuth && param.section && strcmp(param.section, "Auth") == 0) {
            continue;
        }
        JsonVariantConst val = cfg[param.variableName];
        if (val.isNull()) {
            continue;
        }

        switch (param.type) {
        case ParamType::String: {
            String strVal = val.as<String>();
            *static_cast<std::string *>(param.valuePtr) = strVal.c_str();
            m_preferences.putString(param.variableName, strVal.c_str());
            appliedCount++;
            break;
        }
        case ParamType::Int:
        case ParamType::Color:
        case ParamType::ComboBox: {
            int intVal = val.as<int>();
            *static_cast<int *>(param.valuePtr) = intVal;
            m_preferences.putInt(param.variableName, intVal);
            appliedCount++;
            break;
        }
        case ParamType::Bool: {
            bool boolVal = val.as<bool>();
            *static_cast<bool *>(param.valuePtr) = boolVal;
            m_preferences.putBool(param.variableName, boolVal);
            appliedCount++;
            break;
        }
        case ParamType::Float: {
            float floatVal = val.as<float>();
            *static_cast<float *>(param.valuePtr) = floatVal;
            m_preferences.putFloat(param.variableName, floatVal);
            appliedCount++;
            break;
        }
        }
        triggerChangeCallbacks(param.section, param.variableName);
    }

    if (appliedCount == 0) {
        errorMsg = "No matching configuration keys found in backup";
        return false;
    }

    Log.infoln("Restored %d configuration values from JSON backup", appliedCount);
    m_requiresRestart = true;
    return true;
}
