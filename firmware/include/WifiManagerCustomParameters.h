#ifndef WIFIMGR_CUSTOM_PARAMETERS_H
#define WIFIMGR_CUSTOM_PARAMETERS_H

#include "OrbsWiFiManager.h"
#include "Utils.h"
#include <vector>

const char checkboxHtml[] = "type='checkbox'";
const char checkboxHtmlChecked[] = "type='checkbox' checked";
const char colorHtml[] = "type='color'";
const char numberHtml[] = "type='number'";

class StringParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    StringParameter(const char *id, const char *placeholder, std::string value, const int length = 30)
        : WiFiManagerParameter(id, placeholder, value.c_str(), length) {
    }

    std::string getValue() {
        return WiFiManagerParameter::getValue();
    }
};

class IPAddressParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    IPAddressParameter(const char *id, const char *placeholder, IPAddress address) {
        init(id, placeholder, address.toString().c_str(), 16, "", WFM_LABEL_BEFORE);
    }

    bool getValue(IPAddress &ip) {
        return ip.fromString(WiFiManagerParameter::getValue());
    }
};

class IntParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    IntParameter(const char *id, const char *placeholder, long value, const uint8_t length = 10) {
        init(id, placeholder, String(value).c_str(), length, numberHtml, WFM_LABEL_BEFORE);
    }

    long getValue() {
        return String(WiFiManagerParameter::getValue()).toInt();
    }
};

class BoolParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    BoolParameter(const char *id, const char *placeholder, bool value, const uint8_t length = 2) {
        // We use 1 as value here and check later if the argument was passed back when submitting the form
        // If the checkbox is checked, the argument will be there
        init(id, placeholder, "1", length, value ? checkboxHtmlChecked : checkboxHtml, WFM_LABEL_BEFORE);
    }

    bool getValue(WiFiManager &wm) {
        // If the checkbox is selected, the call to "/paramsave" will have an argument with our id
        bool checked = wm.server && wm.server->hasArg(_id);
        _customHTML = checked ? checkboxHtmlChecked : checkboxHtml;
        return checked;
    }
};

class ColorParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    ColorParameter(const char *id, const char *placeholder, int value, const uint8_t length = 8) {
        init(id, placeholder, Utils::rgb565ToRgb888html(value).c_str(), length, colorHtml, WFM_LABEL_BEFORE);
    }

    int getValue() {
        return Utils::rgb888htmlToRgb565(WiFiManagerParameter::getValue());
    }
};

class ComboBoxParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    ComboBoxParameter(const char *id, const char *placeholder, String options[], int numOptions, int value, const uint8_t length = 0)
        : m_id(id), m_placeholder(placeholder) {
        m_options.reserve(numOptions > 0 ? numOptions : 0);
        for (int i = 0; i < numOptions; i++) {
            m_options.push_back(options[i]);
        }
        rebuildHtml(value);
        // Set id as label here, otherwise WifiMgr will show an input
        init(NULL, id, nullptr, 0, htmlBuffer, WFM_LABEL_AFTER);
    }

    ComboBoxParameter(const ComboBoxParameter &) = delete;
    ComboBoxParameter &operator=(const ComboBoxParameter &) = delete;

    ~ComboBoxParameter() {
        // cleanup memory
        delete[] htmlBuffer;
    }

    int getValue(WiFiManager &wm) {
        // The combobox will return its value via "/paramsave" argument
        int val = 0;
        if (wm.server && wm.server->hasArg(_label)) {
            val = wm.server->arg(_label).toInt();
        }
        rebuildHtml(val);
        return val;
    }

private:
    void rebuildHtml(int value) {
        delete[] htmlBuffer;
        String html = "<label for='" + m_id + "'>" + m_placeholder + "</label><br/><select id='" + m_id + "' name='" + m_id + "'>";
        for (size_t i = 0; i < m_options.size(); i++) {
            html += "<option value='" + String(i) + "'" + (value == static_cast<int>(i) ? " selected>" : ">") + m_options[i] + "</option>";
        }
        html += "</select>";
        htmlBuffer = Utils::createConstCharBuffer(html.c_str());
        _customHTML = htmlBuffer;
    }

    String m_id;
    String m_placeholder;
    std::vector<String> m_options;
    const char *htmlBuffer = nullptr;
};

class FloatParameter : public WiFiManagerParameter {
    using WiFiManagerParameter::getValue; // make parent function private
public:
    FloatParameter(const char *id, const char *placeholder, float value, const uint8_t length = 10) {
        init(id, placeholder, String(value, 4).c_str(), length, "", WFM_LABEL_BEFORE);
    }

    float getValue() {
        return String(WiFiManagerParameter::getValue()).toFloat();
    }
};

#endif // WIFIMGR_CUSTOM_PARAMETERS_H
