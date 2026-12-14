#ifndef ORBS_WIFI_MANAGER_H
#define ORBS_WIFI_MANAGER_H

#include "OrbsWiFiManagerConfig.h"
#include <WiFiManager.h>

/**
 * We override WiFiManager in order to enable "_showBack" (show back buttons on WebPortal pages).
 * Currently, there is no setter for this in WiFiManager and overriding makes updating
 * the library easier than including the library source
 */
class OrbsWiFiManager : public WiFiManager {
public:
    OrbsWiFiManager() {
        _showBack = true;
        _paramsInWifi = false; // Keep widget parameters on /param even when "param" is omitted from the Home menu
        setTitle("Info Orbs");
    }

    static String escapeHtmlAttr(const char *raw) {
        if (!raw) {
            return "";
        }
        String out;
        out.reserve(strlen(raw));
        for (const char *p = raw; *p != '\0'; ++p) {
            switch (*p) {
            case '&':
                out += F("&amp;");
                break;
            case '<':
                out += F("&lt;");
                break;
            case '>':
                out += F("&gt;");
                break;
            case '"':
                out += F("&quot;");
                break;
            case '\'':
                out += F("&#39;");
                break;
            default:
                out += *p;
                break;
            }
        }
        return out;
    }

    // Stream /param using chunked transfer encoding so large parameter lists never
    // exhaust contiguous heap trying to build a single ~40 KB String in WiFiManager::handleParam().
    void handleParamChunked() {
        if (!server) {
            return;
        }
        handleRequest();

        server->setContentLength(CONTENT_LENGTH_UNKNOWN);
        server->send(200, "text/html", "");

        String head = getHTTPHead(FPSTR(S_titleparam));
        String formStart = FPSTR(HTTP_FORM_START);
        formStart.replace(FPSTR(T_v), F("paramsave"));
        server->sendContent(head);
        server->sendContent(formStart);

        if (_paramsCount > 0) {
            String tpl = FPSTR(HTTP_FORM_LABEL);
            tpl += FPSTR(HTTP_FORM_PARAM);
            bool tok_I = tpl.indexOf(FPSTR(T_I)) > 0;
            bool tok_i = tpl.indexOf(FPSTR(T_i)) > 0;
            bool tok_n = tpl.indexOf(FPSTR(T_n)) > 0;
            bool tok_p = tpl.indexOf(FPSTR(T_p)) > 0;
            bool tok_t = tpl.indexOf(FPSTR(T_t)) > 0;
            bool tok_l = tpl.indexOf(FPSTR(T_l)) > 0;
            bool tok_v = tpl.indexOf(FPSTR(T_v)) > 0;
            bool tok_c = tpl.indexOf(FPSTR(T_c)) > 0;

            char valLength[8];
            String chunk;
            chunk.reserve(2048);

            for (int i = 0; i < _paramsCount; i++) {
                if (!_params[i]) {
                    continue;
                }
                String pitem;
                if (_params[i]->getID() != nullptr) {
                    switch (_params[i]->getLabelPlacement()) {
                    case WFM_LABEL_BEFORE:
                        pitem = FPSTR(HTTP_FORM_LABEL);
                        pitem += FPSTR(HTTP_FORM_PARAM);
                        break;
                    case WFM_LABEL_AFTER:
                        pitem = FPSTR(HTTP_FORM_PARAM);
                        pitem += FPSTR(HTTP_FORM_LABEL);
                        break;
                    default:
                        pitem = FPSTR(HTTP_FORM_PARAM);
                        break;
                    }
                    if (tok_I)
                        pitem.replace(FPSTR(T_I), String(FPSTR(S_parampre)) + String(i));
                    if (tok_i)
                        pitem.replace(FPSTR(T_i), _params[i]->getID());
                    if (tok_n)
                        pitem.replace(FPSTR(T_n), _params[i]->getID());
                    if (tok_p)
                        pitem.replace(FPSTR(T_p), FPSTR(T_t));
                    snprintf(valLength, sizeof(valLength), "%d", _params[i]->getValueLength());
                    if (tok_l)
                        pitem.replace(FPSTR(T_l), valLength);
                    // Substitute trusted custom HTML ({c}) before user-controlled label/value
                    // so stored values containing "{c}" cannot trigger secondary token expansion.
                    if (tok_c)
                        pitem.replace(FPSTR(T_c), _params[i]->getCustomHTML());
                    if (tok_t)
                        pitem.replace(FPSTR(T_t), escapeHtmlAttr(_params[i]->getLabel()));
                    if (tok_v)
                        pitem.replace(FPSTR(T_v), escapeHtmlAttr(_params[i]->getValue()));
                } else {
                    pitem = _params[i]->getCustomHTML();
                }

                chunk += pitem;
                if (chunk.length() >= 1536) {
                    server->sendContent(chunk);
                    chunk = "";
                }
            }
            if (chunk.length() > 0) {
                server->sendContent(chunk);
            }
        }

        String tail = FPSTR(HTTP_FORM_END);
        if (_showBack) {
            tail += FPSTR(HTTP_BACKBTN);
        }
        reportStatus(tail);
        tail += FPSTR(HTTP_END);
        server->sendContent(tail);
        server->sendContent("");
    }
};

#endif // ORBS_WIFI_MANAGER_H