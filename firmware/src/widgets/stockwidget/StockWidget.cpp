#include "StockWidget.h"
#include "StockTranslations.h"
#include "TaskFactory.h"
#include <ArduinoJson.h>
#include <ArduinoLog.h>
#include <HTTPClient.h>
#include <cmath>

StockWidget::StockWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config) {
    addDrawRefreshFrequency(STOCK_DRAW_DELAY);
    addUpdateRefreshFrequency(STOCK_UPDATE_DELAY);

    m_enabled = (INCLUDE_STOCK == WIDGET_ON);

    m_config.addConfigBool("StockWidget", "stocksEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigString("StockWidget", "stockList", &m_stockList, 200, t_stockList);
    m_config.addConfigComboBox("StockWidget", "stockchgFmt", &m_stockchangeformat, t_stockChangeFormats, t_stockChangeFormat, true);
    int savedSwitch = m_config.getConfigInt("stockPaginate", m_switchinterval);
    m_autoPaginate = (savedSwitch > 0);
    if (savedSwitch <= 0) {
        m_switchinterval = 10;
    }
    m_config.addConfigBool("StockWidget", "stockAutoPag", &m_autoPaginate, t_stockAutoPaginate, true);
    m_config.addConfigInt("StockWidget", "stockPaginate", &m_switchinterval, t_stockSwitchInterval, true);
    m_config.addConfigInt("StockWidget", "stockRefMin", &m_refreshMinutes, t_stockRefreshInterval, true);
    m_config.setLiveUpdatable("StockWidget", "stockAutoPag");
    m_config.setLiveUpdatable("StockWidget", "stockPaginate");
    m_config.setLiveUpdatable("StockWidget", "stockRefMin");

    auto applyRefreshInterval = [this]() {
        // 5-minute floor keeps TwelveData free-tier usage safely below 800 calls/day
        int mins = constrain(m_refreshMinutes, 5, 1440);
        m_refreshMinutes = mins;
        if (m_updateTimer) {
            m_updateTimer->setInterval(static_cast<uint32_t>(mins) * 60000UL);
        }
    };
    applyRefreshInterval();
    m_config.addOnChangeCallback("StockWidget", [this, applyRefreshInterval](const char *, const char *varName) {
        if (strcmp(varName, "stockRefMin") == 0) {
            applyRefreshInterval();
            if (m_updateTimer) {
                m_updateTimer->reset();
            }
            Log.infoln("StockWidget refresh interval set to %d min", m_refreshMinutes);
        }
    });

    m_stockCount = 0;
    size_t listLen = m_stockList.size();
    if (listLen > 200) {
        Log.warningln("Stock list exceeds 200 chars, truncating");
        listLen = 200;
    }

    auto sanitizeSymbol = [](const String &rawIn) -> String {
        String raw = rawIn;
        raw.trim();
        String symbol;
        symbol.reserve(raw.length());
        bool prevSpace = false;
        for (size_t c = 0; c < raw.length(); c++) {
            char ch = raw[c];
            if (isAlphaNumeric(ch) || ch == '.' || ch == ':' || ch == '-' || ch == '/' || ch == '_' || ch == '&' || ch == '=') {
                symbol += ch;
                prevSpace = false;
            } else if (ch == ' ' && !prevSpace && !symbol.isEmpty()) {
                symbol += ch;
                prevSpace = true;
            }
        }
        symbol.trim();
        return symbol;
    };

    const int8_t maxPages = MAX_STOCKS / NUM_SCREENS;
    bool hasPageSep = (m_stockList.find('|') != std::string::npos);

    if (hasPageSep) {
        size_t pageStart = 0;
        int8_t pageIdx = 0;
        while (pageStart <= listLen && pageIdx < maxPages) {
            size_t pipe = m_stockList.find('|', pageStart);
            if (pipe == std::string::npos || pipe > listLen) {
                pipe = listLen;
            }
            int8_t slot = 0;
            size_t tokStart = pageStart;
            while (tokStart <= pipe && slot < NUM_SCREENS) {
                size_t comma = m_stockList.find(',', tokStart);
                if (comma == std::string::npos || comma > pipe) {
                    comma = pipe;
                }
                String symbol = sanitizeSymbol(String(m_stockList.substr(tokStart, comma - tokStart).c_str()));
                if (!symbol.isEmpty()) {
                    int8_t idx = pageIdx * NUM_SCREENS + slot;
                    StockDataModel stockModel;
                    stockModel.setSymbol(symbol);
                    m_stocks[idx] = stockModel;
                    if (idx + 1 > m_stockCount) {
                        m_stockCount = idx + 1;
                    }
                    slot++;
                }
                if (comma >= pipe) {
                    break;
                }
                tokStart = comma + 1;
            }
            if (slot > 0) {
                pageIdx++;
            }
            if (pipe >= listLen) {
                break;
            }
            pageStart = pipe + 1;
        }
    } else {
        size_t start = 0;
        while (start <= listLen) {
            size_t comma = m_stockList.find(',', start);
            if (comma == std::string::npos || comma > listLen) {
                comma = listLen;
            }
            String symbol = sanitizeSymbol(String(m_stockList.substr(start, comma - start).c_str()));
            if (!symbol.isEmpty()) {
                if (m_stockCount >= MAX_STOCKS) {
                    Log.warningln("MAX STOCKS UNABLE TO ADD MORE");
                    break;
                }
                StockDataModel stockModel;
                stockModel.setSymbol(symbol);
                m_stocks[m_stockCount] = stockModel;
                m_stockCount++;
            }
            if (comma >= listLen) {
                break;
            }
            start = comma + 1;
        }
    }

    m_pageCount = (m_stockCount > 0) ? ((m_stockCount + NUM_SCREENS - 1) / NUM_SCREENS) : 0;
    addButtonAction(BUTTON_OK, BTN_SHORT, "Next Page", [this]() { nextPage(); });
    addButtonAction(BUTTON_OK, BTN_LONG, "Refresh", [this]() { changeMode(); });
    Log.infoln("StockWidget initialized");
    Log.traceln("StockWidget Pages: %d across %d symbols.", m_pageCount, m_stockCount);
}

void StockWidget::setup() {
    if (m_stockCount == 0) {
        Log.warningln("No stock tickers available");
        return;
    }
    m_prevMillisSwitch = millis();
}

void StockWidget::draw(bool force) {
    if (m_stockCount == 0) {
        if (force) {
            m_manager.clearAllScreens();
            m_dirtyOrbs = 0;
        }
        return;
    }

    int8_t startIdx = m_page * NUM_SCREENS;
    if (force) {
        m_dirtyOrbs = 0x1F;
    } else {
        for (int8_t displayIndex = 0; displayIndex < NUM_SCREENS; displayIndex++) {
            int8_t i = startIdx + displayIndex;
            if (i < MAX_STOCKS && m_stocks[i].getStatus() != STOCK_EMPTY && m_stocks[i].isChanged()) {
                m_dirtyOrbs |= static_cast<uint8_t>(1u << displayIndex);
            }
        }
    }

    if (m_dirtyOrbs != 0) {
        m_manager.setFont(DEFAULT_FONT);
        for (int8_t displayIndex = 0; displayIndex < NUM_SCREENS; displayIndex++) {
            uint8_t bit = static_cast<uint8_t>(1u << displayIndex);
            if ((m_dirtyOrbs & bit) == 0) {
                continue;
            }
            m_dirtyOrbs &= static_cast<uint8_t>(~bit);
            int8_t i = startIdx + displayIndex;
            if (i < MAX_STOCKS && m_stocks[i].getStatus() != STOCK_EMPTY) {
                Log.traceln("StockWidget::draw - %s", m_stocks[i].getSymbol().c_str());
                displayStock(displayIndex, m_stocks[i]);
                m_stocks[i].setChangedStatus(false);
            } else {
                m_manager.clearScreen(displayIndex);
            }
            if (displayIndex == NUM_SCREENS / 2 && m_pageCount > 1) {
                drawPageIndicator();
            }
            break; // Draw 1 orb per loop() pass so buttons & WebPortal stay responsive
        }
        if (m_dirtyOrbs != 0) {
            requestDraw();
        }
    }

    if (!force && m_dirtyOrbs == 0 && m_pageCount > 1 && m_autoPaginate && m_switchinterval > 0 &&
        (millis() - m_prevMillisSwitch >= static_cast<unsigned long>(m_switchinterval) * 1000UL)) {
        nextPage();
    }
}

String StockWidget::buildSymbolParam(uint16_t indexMask) {
    String symbolParam;
    for (int8_t i = 0; i < m_stockCount && i < MAX_STOCKS; i++) {
        if ((indexMask & (1u << i)) == 0) {
            continue;
        }
        String encodedSymbol = m_stocks[i].getSymbol();
        encodedSymbol.replace(" ", "%20");

        bool duplicate = false;
        for (int8_t j = 0; j < i; j++) {
            if ((indexMask & (1u << j)) != 0) {
                String prevSymbol = m_stocks[j].getSymbol();
                prevSymbol.replace(" ", "%20");
                if (prevSymbol.equalsIgnoreCase(encodedSymbol)) {
                    duplicate = true;
                    break;
                }
            }
        }
        if (!duplicate) {
            if (!symbolParam.isEmpty()) {
                symbolParam += ",";
            }
            symbolParam += encodedSymbol;
        }
    }
    return symbolParam;
}

void StockWidget::queueStockRequest(uint16_t indexMask, bool highPriority) {
    if (indexMask == 0) {
        return;
    }

    String symbolParam = buildSymbolParam(indexMask);
    if (symbolParam.isEmpty()) {
        return;
    }

    String url = String(STOCK_API_URL) + "?apikey=" + String(STOCK_API_KEY) + "&symbol=" + symbolParam;
    Log.traceln("StockWidget::update - queueing: %s", symbolParam.c_str());

    auto task = TaskFactory::createHttpGetTask(url, [this, indexMask](int httpCode, const String &response) {
        processBatchResponse(indexMask, httpCode, response);
    });

    if (TaskManager::getInstance()->addTask(std::move(task), highPriority)) {
        for (int8_t i = 0; i < m_stockCount && i < MAX_STOCKS; i++) {
            if ((indexMask & (1u << i)) != 0) {
                m_stocks[i].setStatus(STOCK_UPDATING);
            }
        }
    } else {
        Log.warningln("StockWidget failed to queue update for %s", symbolParam.c_str());
    }
}

bool StockWidget::isItTimeToUpdate() {
    if (Widget::isItTimeToUpdate()) {
        m_errorOnlyUpdate = false;
        return true;
    }
    bool hasError = false;
    bool hasUpdating = false;
    for (int8_t i = 0; i < m_stockCount && i < MAX_STOCKS; i++) {
        StockStatus st = m_stocks[i].getStatus();
        if (st == STOCK_ERROR) {
            hasError = true;
        } else if (st == STOCK_UPDATING) {
            hasUpdating = true;
        }
    }
    if (hasError && !hasUpdating && (millis() - m_lastErrorRetryMs >= m_errorRetryDelayMs)) {
        m_errorOnlyUpdate = true;
        m_lastErrorRetryMs = millis();
        m_errorRetryDelayMs = min<unsigned long>(m_errorRetryDelayMs * 2UL, 120000UL);
        Log.infoln("StockWidget retrying errored batch(es)");
        return true;
    }
    return false;
}

void StockWidget::update(bool force) {
    if (m_stockCount == 0 || m_pageCount == 0) {
        return;
    }
    const bool errorOnly = (m_errorOnlyUpdate && !force);
    m_errorOnlyUpdate = false;

    // Queue requests one page (up to NUM_SCREENS symbols) at a time so the visible page
    // loads in a single batched HTTPS request. Iterate in reverse when pushing to front.
    for (int8_t pageStep = 0; pageStep < m_pageCount; pageStep++) {
        int8_t pageOffset = force ? (m_pageCount - 1 - pageStep) : pageStep;
        int8_t pageIdx = (m_page + pageOffset) % m_pageCount;
        int8_t startIdx = pageIdx * NUM_SCREENS;
        int8_t endIdx = startIdx + NUM_SCREENS;
        if (endIdx > m_stockCount) {
            endIdx = m_stockCount;
        }

        uint16_t batchMask = 0;
        uint16_t individualMask = 0;
        uint16_t updatingBatchMask = 0;
        uint16_t updatingIndividualMask = 0;

        for (int8_t i = startIdx; i < endIdx; i++) {
            StockDataModel &stock = m_stocks[i];
            StockStatus status = stock.getStatus();

            if (status == STOCK_EMPTY) {
                continue;
            }
            if (status == STOCK_INVALID && !force) {
                continue;
            }
            if (errorOnly && status != STOCK_ERROR) {
                continue;
            }

            // Tickers with embedded query parameters (e.g. "APC&country=Germany") must be requested individually
            bool hasQueryParams = (stock.getSymbol().indexOf('&') != -1);
            uint16_t bit = static_cast<uint16_t>(1u << i);

            if (status == STOCK_UPDATING) {
                if (force) {
                    if (hasQueryParams) {
                        updatingIndividualMask |= bit;
                    } else {
                        updatingBatchMask |= bit;
                    }
                }
                continue;
            }

            if (hasQueryParams) {
                individualMask |= bit;
            } else {
                batchMask |= bit;
            }
        }

        if (force) {
            for (int8_t i = endIdx - 1; i >= startIdx; i--) {
                if ((updatingIndividualMask & (1u << i)) != 0) {
                    String url = String(STOCK_API_URL) + "?apikey=" + String(STOCK_API_KEY) + "&symbol=" + buildSymbolParam(1u << i);
                    TaskManager::getInstance()->promoteTask(url);
                }
            }
            if (updatingBatchMask != 0) {
                String url = String(STOCK_API_URL) + "?apikey=" + String(STOCK_API_KEY) + "&symbol=" + buildSymbolParam(updatingBatchMask);
                TaskManager::getInstance()->promoteTask(url);
            }
            for (int8_t i = endIdx - 1; i >= startIdx; i--) {
                if ((individualMask & (1u << i)) != 0) {
                    queueStockRequest(static_cast<uint16_t>(1u << i), true);
                }
            }
            queueStockRequest(batchMask, true);
        } else {
            queueStockRequest(batchMask, false);
            for (int8_t i = startIdx; i < endIdx; i++) {
                if ((individualMask & (1u << i)) != 0) {
                    queueStockRequest(static_cast<uint16_t>(1u << i), false);
                }
            }
        }
    }
}

void StockWidget::applyQuoteJson(StockDataModel &stock, JsonVariantConst quoteObj) {
    // https://twelvedata.com/docs#errors
    if (quoteObj.isNull() || !quoteObj.is<JsonObjectConst>()) {
        Log.errorln("Missing stock quote object for %s", stock.getSymbol().c_str());
        stock.setStatus(STOCK_ERROR);
        return;
    }

    bool isApiError = (quoteObj["status"] == "error") || !quoteObj["code"].isNull();
    if (isApiError) {
        int apiCode = quoteObj["code"].as<int>();
        String apiMsg = quoteObj["message"].is<const char *>() ? quoteObj["message"].as<String>() : String("unknown error");
        if (apiCode == 400 || apiCode == 404) {
            Log.warningln("The specified data can not be found (%d): %s - %s", apiCode, stock.getSymbol().c_str(), apiMsg.c_str());
            stock.setStatus(STOCK_INVALID);
        } else {
            Log.errorln("Stock API error (%d) for %s: %s", apiCode, stock.getSymbol().c_str(), apiMsg.c_str());
            stock.setStatus(STOCK_ERROR);
        }
        return;
    }

    if (quoteObj["close"].isNull() || !quoteObj["symbol"].is<const char *>()) {
        Log.errorln("Incomplete stock quote payload for %s", stock.getSymbol().c_str());
        stock.setStatus(STOCK_ERROR);
        return;
    }

    String company = quoteObj["name"].is<const char *>() ? quoteObj["name"].as<String>() : String("");
    String ticker = quoteObj["symbol"].as<String>();
    String currency = quoteObj["currency"].is<const char *>() ? quoteObj["currency"].as<String>() : String("");

    stock.setCurrentPrice(quoteObj["close"].as<float>())
        .setPercentChange(quoteObj["percent_change"].as<float>() / 100.0f)
        .setPriceChange(quoteObj["change"].as<float>())
        .setHighPrice(quoteObj["fifty_two_week"]["high"].as<float>())
        .setLowPrice(quoteObj["fifty_two_week"]["low"].as<float>())
        .setCompany(company)
        .setTicker(ticker)
        .setCurrencySymbol(currency)
        .setHasValidData(true)
        .setStatus(STOCK_READY);
}

void StockWidget::processBatchResponse(uint16_t indexMask, int httpCode, const String &response) {
    int8_t firstIdx = -1;
    uint8_t count = 0;
    for (int8_t i = 0; i < MAX_STOCKS; i++) {
        if ((indexMask & (1u << i)) != 0) {
            if (firstIdx == -1) {
                firstIdx = i;
            }
            count++;
        }
    }

    auto markAllStatus = [&](StockStatus status) {
        if (status == STOCK_ERROR) {
            m_lastErrorRetryMs = millis();
        }
        for (int8_t i = 0; i < MAX_STOCKS; i++) {
            if ((indexMask & (1u << i)) != 0) {
                m_stocks[i].setStatus(status);
            }
        }
    };

    if (httpCode != HTTP_CODE_OK) {
        Log.errorln("HTTP request failed for %u stock(s), error: %d", static_cast<unsigned int>(count), httpCode);
        markAllStatus(STOCK_ERROR);
        requestDraw();
        return;
    }

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
        Log.errorln("deserializeJson() failed for stock batch: %s", error.c_str());
        markAllStatus(STOCK_ERROR);
        requestDraw();
        return;
    }

    // Top-level API error (e.g., invalid API key 401, rate limit 429, or single-symbol 400/404)
    if ((doc["status"] == "error") || !doc["code"].isNull()) {
        if (count == 1 && firstIdx >= 0) {
            applyQuoteJson(m_stocks[firstIdx], doc.as<JsonVariantConst>());
        } else {
            int apiCode = doc["code"].as<int>();
            String apiMsg = doc["message"].is<const char *>() ? doc["message"].as<String>() : String("unknown error");
            Log.errorln("Stock batch API error (%d): %s", apiCode, apiMsg.c_str());
            markAllStatus(STOCK_ERROR);
        }
        requestDraw();
        return;
    }

    // Single-symbol flat response: {"symbol": "SPY", "close": "...", ...}
    if (!doc["close"].isNull() && !doc["close"].is<JsonObjectConst>() && doc["symbol"].is<const char *>()) {
        JsonVariantConst root = doc.as<JsonVariantConst>();
        for (int8_t i = 0; i < MAX_STOCKS; i++) {
            if ((indexMask & (1u << i)) != 0) {
                applyQuoteJson(m_stocks[i], root);
            }
        }
        requestDraw();
        return;
    }

    // Multi-symbol keyed response: {"BTC/USD": {...}, "SPY": {...}}
    JsonObjectConst rootObj = doc.as<JsonObjectConst>();
    for (int8_t i = 0; i < MAX_STOCKS; i++) {
        if ((indexMask & (1u << i)) == 0) {
            continue;
        }
        StockDataModel &stock = m_stocks[i];
        const String &sym = stock.getSymbol();

        JsonVariantConst quoteObj = rootObj[sym];
        if (quoteObj.isNull()) {
            String upperSym = sym;
            upperSym.toUpperCase();
            quoteObj = rootObj[upperSym];
        }
        if (quoteObj.isNull()) {
            for (JsonPairConst kv : rootObj) {
                String keyStr(kv.key().c_str());
                if (keyStr.equalsIgnoreCase(sym)) {
                    quoteObj = kv.value();
                    break;
                }
                if (kv.value().is<JsonObjectConst>() && kv.value()["symbol"].is<const char *>()) {
                    String nestedSym(kv.value()["symbol"].as<const char *>());
                    if (nestedSym.equalsIgnoreCase(sym)) {
                        quoteObj = kv.value();
                        break;
                    }
                }
            }
        }

        applyQuoteJson(stock, quoteObj);
    }
    uint8_t readyCount = 0;
    for (int8_t i = 0; i < MAX_STOCKS; i++) {
        if ((indexMask & (1u << i)) != 0 && m_stocks[i].getStatus() == STOCK_READY) {
            readyCount++;
        }
    }
    if (readyCount > 0) {
        m_errorRetryDelayMs = 20000UL;
    }
    Log.infoln("Stock batch updated: %u/%u ready", static_cast<unsigned int>(readyCount), static_cast<unsigned int>(count));
    requestDraw();
}

void StockWidget::changeMode() {
    update(true);
}

void StockWidget::displayStock(int8_t displayIndex, StockDataModel &stock) {
    Log.infoln("displayStock - %s ~ %s", stock.getSymbol().c_str(), stock.getCurrentPrice(2).c_str());
    m_manager.clearScreen(displayIndex);
    m_manager.setFontColor(TFT_WHITE, TFT_BLACK);

    const int centre = ScreenCenterX;
    const uint16_t trackColor = m_manager.color565(36, 40, 48);
    const uint16_t mutedColor = m_manager.color565(152, 162, 178);
    const uint16_t dividerColor = m_manager.color565(42, 46, 56);

    StockStatus status = stock.getStatus();
    if (status == STOCK_EMPTY) {
        return;
    }

    if (status == STOCK_INVALID) {
        uint16_t errCol = m_manager.color565(255, 82, 92);
        m_manager.drawSmoothArc(centre, centre, 117, 113, 0, 360, errCol, TFT_BLACK, false);
        m_manager.setFontColor(errCol, TFT_BLACK);
        m_manager.drawCentreString(i18nStr(t_invalid), centre, centre - 18, 16);
        m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
        m_manager.drawFittedString(stock.getSymbol(), centre, centre + 16, 170, 26, Align::MiddleCenter);
        return;
    }

    if (status == STOCK_ERROR && !stock.hasValidData()) {
        uint16_t errCol = m_manager.color565(255, 82, 92);
        m_manager.drawSmoothArc(centre, centre, 117, 113, 0, 360, errCol, TFT_BLACK, false);
        m_manager.setFontColor(errCol, TFT_BLACK);
        m_manager.drawCentreString(i18nStr(t_error), centre, centre - 18, 16);
        m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
        m_manager.drawFittedString(stock.getSymbol(), centre, centre + 16, 170, 26, Align::MiddleCenter);
        return;
    }

    if ((status == STOCK_UNINITIALIZED || status == STOCK_UPDATING) && !stock.hasValidData()) {
        uint16_t loadCol = m_manager.color565(31, 163, 236);
        m_manager.drawSmoothArc(centre, centre, 117, 113, 0, 360, trackColor, TFT_BLACK, false);
        m_manager.drawSmoothArc(centre, centre, 117, 113, 135, 225, loadCol, TFT_BLACK, true);
        m_manager.setFontColor(mutedColor, TFT_BLACK);
        m_manager.drawCentreString(i18nStr(t_loadingData), centre, centre - 18, 15);
        m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
        m_manager.drawFittedString(stock.getSymbol(), centre, centre + 16, 170, 26, Align::MiddleCenter);
        return;
    }

    // STOCK_READY (or STOCK_UPDATING / STOCK_ERROR with valid cached data)
    float pct = stock.getPercentChange();
    bool isDown = (pct < 0.0f);
    uint16_t accentColor = isDown ? m_manager.color565(255, 82, 92) : m_manager.color565(46, 220, 122);
    uint16_t pillBg = isDown ? m_manager.color565(56, 18, 22) : m_manager.color565(14, 50, 30);

    // 1. Outer bezel performance ring: full subtle track + proportional move arc from 12 o'clock (180 deg)
    m_manager.drawSmoothArc(centre, centre, 117, 111, 0, 360, trackColor, TFT_BLACK, false);
    float absPct = fabsf(pct);
    float ratio = absPct / 5.0f; // +/-5% fills a full 180-degree half bezel
    if (ratio > 1.0f) {
        ratio = 1.0f;
    }
    uint32_t sweep = 14U + static_cast<uint32_t>(roundf(ratio * 166.0f));
    if (isDown) {
        m_manager.drawSmoothArc(centre, centre, 117, 111, 180U - sweep, 180U, accentColor, TFT_BLACK, true);
    } else {
        m_manager.drawSmoothArc(centre, centre, 117, 111, 180U, 180U + sweep, accentColor, TFT_BLACK, true);
    }

    // 2. Ticker & Company name
    m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
    m_manager.drawFittedString(stock.getTicker(), centre, 50, 136, 30, Align::MiddleCenter);

    String company = stock.getCompany();
    if (company.length() > 24) {
        company = company.substring(0, 23) + ".";
    }
    m_manager.setFontColor(mutedColor, TFT_BLACK);
    m_manager.drawFittedString(company, centre, 76, 174, 15, Align::MiddleCenter);

    // Subtle divider
    m_manager.drawLine(40, 91, 200, 91, dividerColor);

    // 3. Hero current price
    String priceStr = stock.getCurrencySymbol() + stock.getCurrentPrice(2);
    m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
    m_manager.drawFittedString(priceStr, centre, 116, 198, 40, Align::MiddleCenter);

    // 4. Rounded change pill badge with directional triangle
    String changeText;
    if (!m_stockchangeformat) {
        changeText = (pct > 0.0f ? "+" : "") + stock.getPercentChange(2) + "%";
    } else {
        float chg = stock.getPriceChange();
        changeText = (chg > 0.0f ? "+" : "") + stock.getCurrencySymbol() + stock.getPriceChange(2);
    }
    const int pillY = 156;
    const int pillR = 14;
    const int pillHalfW = 58;
    m_manager.fillRect(centre - pillHalfW, pillY - pillR, pillHalfW * 2, pillR * 2 + 1, pillBg);
    m_manager.fillCircle(centre - pillHalfW, pillY, pillR, pillBg);
    m_manager.fillCircle(centre + pillHalfW, pillY, pillR, pillBg);

    // Small directional triangle on left side of pill
    const int triX = centre - pillHalfW + 6;
    if (isDown) {
        m_manager.fillTriangle(triX - 5, pillY - 3, triX + 5, pillY - 3, triX, pillY + 4, accentColor);
    } else {
        m_manager.fillTriangle(triX - 5, pillY + 4, triX + 5, pillY + 4, triX, pillY - 3, accentColor);
    }
    m_manager.setFontColor(accentColor, pillBg);
    m_manager.drawFittedString(changeText, centre + 8, pillY, 108, 19, Align::MiddleCenter);

    // 5. 52-Week Range Bar + compact Low / High labels (above pagination dots at y=231)
    float low52 = stock.getLowPrice();
    float high52 = stock.getHighPrice();
    float cur = stock.getCurrentPrice();
    if (high52 > low52) {
        const int barLeft = 60;
        const int barRight = 180;
        const int barW = barRight - barLeft;
        const int barY = 188;
        const int barH = 5;

        float pos = (cur - low52) / (high52 - low52);
        if (pos < 0.0f)
            pos = 0.0f;
        if (pos > 1.0f)
            pos = 1.0f;
        int fillW = static_cast<int>(roundf(pos * static_cast<float>(barW)));
        int pipX = barLeft + fillW;

        m_manager.fillRect(barLeft, barY, barW, barH, trackColor);
        m_manager.fillCircle(barLeft, barY + barH / 2, barH / 2, trackColor);
        m_manager.fillCircle(barRight, barY + barH / 2, barH / 2, trackColor);

        if (fillW > 0) {
            m_manager.fillRect(barLeft, barY, fillW, barH, accentColor);
            m_manager.fillCircle(barLeft, barY + barH / 2, barH / 2, accentColor);
        }
        m_manager.fillCircle(pipX, barY + barH / 2, 4, TFT_BLACK);
        m_manager.fillCircle(pipX, barY + barH / 2, 3, TFT_WHITE);

        int8_t lowDigits = (low52 >= 100.0f) ? 0 : ((low52 >= 10.0f) ? 1 : 2);
        int8_t highDigits = (high52 >= 100.0f) ? 0 : ((high52 >= 10.0f) ? 1 : 2);
        m_manager.setFontColor(mutedColor, TFT_BLACK);
        m_manager.drawString(stock.getCurrencySymbol() + stock.getLowPrice(lowDigits), barLeft - 2, 206, 12, Align::MiddleLeft);
        m_manager.drawString(stock.getCurrencySymbol() + stock.getHighPrice(highDigits), barRight + 2, 206, 12, Align::MiddleRight);
    }
}

void StockWidget::drawPageIndicator() {
    if (m_pageCount <= 1) {
        return;
    }
    const int spacing = 12;
    const int y = 231;
    const int startX = ScreenCenterX - ((m_pageCount - 1) * spacing) / 2;

    m_manager.selectScreen(NUM_SCREENS / 2);
    for (int8_t p = 0; p < m_pageCount; p++) {
        int x = startX + p * spacing;
        if (p == m_page) {
            m_manager.fillCircle(x, y, 3, TFT_WHITE);
        } else {
            m_manager.fillCircle(x, y, 2, TFT_DARKGREY);
        }
    }
}

void StockWidget::nextPage() {
    if (m_pageCount <= 1)
        return;
    m_page = (m_page + 1) % m_pageCount;
    Log.traceln("StockWidget Page: %d", m_page + 1);
    draw(true);
    // Reset the timer after drawing so full interval is displayed and no recursion can occur
    m_prevMillisSwitch = millis();
}

String StockWidget::getName() {
    return "Stock";
}
