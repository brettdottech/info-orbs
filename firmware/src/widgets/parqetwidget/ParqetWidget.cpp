#include "ParqetWidget.h"

#include "ParqetTranslations.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <StreamUtils.h>
#include <TaskFactory.h>
#include <iomanip>

ParqetWidget::ParqetWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config),
      m_drawTimer(addDrawRefreshFrequency(PARQET_DRAW_DELAY)),
      m_updateTimer(addUpdateRefreshFrequency(PARQET_UPDATE_DELAY)) {
    Log.traceln("Constructing ParqetWidget, portfolioId=%s", m_portfolioId.c_str());
    m_enabled = (INCLUDE_PARQET == WIDGET_ON);
    m_config.addConfigBool("ParqetWidget", "pqEnabled", &m_enabled, t_enableWidget);
    m_config.addConfigString("ParqetWidget", "pqportfoId", &m_portfolioId, 50, t_pqPortfolioId);
    m_config.addConfigComboBox("ParqetWidget", "pqDefMode", &m_defaultMode, t_pqTimeframes, t_pqTimeframe, true);
    m_config.addConfigComboBox("ParqetWidget", "pqDefPerf", &m_defaultPerfMeasure, t_pqPerfMeasures, t_pqPerfMeasure, true);
    m_config.addConfigComboBox("ParqetWidget", "pqDefPerfCh", &m_defaultPerfChartMeasure, t_pqPerfChartMeasures, t_pqChartMeasure, true);
    m_config.addConfigBool("ParqetWidget", "pqShowClock", &m_showClock, t_pqClock, true);
    m_config.addConfigBool("ParqetWidget", "pqShowTotalScr", &m_showTotalScreen, t_pqTotals, true);
    m_config.addConfigBool("ParqetWidget", "pqShowTotalVal", &m_showTotalValue, t_pqTotalVal, true);
    m_config.addConfigComboBox("ParqetWidget", "pqShowValues", &m_showValues, t_pqShowPriceOrValuesOptions, t_pqShowPriceOrValues, true);
    m_config.addConfigString("ParqetWidget", "pqProxyUrl", &m_proxyUrl, 75, t_pqProxyUrl, true);
    m_curMode = m_defaultMode;
    m_curPerfMeasure = m_defaultPerfMeasure;
    m_curPerfChartMeasure = m_defaultPerfChartMeasure;
    addButtonAction(BUTTON_OK, BTN_SHORT, "Next Page", [this]() { draw(true); });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Timeframe", [this]() {
        m_curMode = (m_curMode + 1) % PARQET_MODE_COUNT;
        update(true);
    });
    addButtonAction(BUTTON_OK, BTN_LONG, "Reset Timeframe", [this]() {
        m_curMode = m_defaultMode;
        update(true);
    });
}

void ParqetWidget::setup() {
    m_time = GlobalTime::getInstance();
    m_holdingsDisplayFrom = 0;
}

void ParqetWidget::draw(bool force) {
    m_manager.setFont(DEFAULT_FONT);
    // Check if we need more than one page
    bool isMultiPage = m_portfolio.getHoldingsCount() > (m_showClock ? 4 : 5);
    // Do we need to update the screens because cycle time is expired
    bool updateByCycle = isMultiPage && (millis() - m_cycleDelayPrev) >= m_cycleDelay;
    // Do we need to update the clock screen?
    bool updateByClock = m_showClock && (millis() - m_clockDelayPrev) >= m_clockDelay;
    // Do we need to update the stock screens?
    bool updateStocks = force || m_changed || updateByCycle;
    if (updateStocks || updateByClock) {
        int8_t stockDisplays = 5;
        int8_t startDisplay = 0;
        if (m_showClock) {
            // Update the clock in every update
            stockDisplays--;
            startDisplay++;
            int8_t curPage = m_holdingsDisplayFrom / stockDisplays + 1;
            int8_t totalPages = (m_portfolio.getHoldingsCount() - 1) / stockDisplays + 1;
            String extra = String(curPage) + "/" + String(totalPages);
            displayClock(0, TFT_BLACK, TFT_WHITE, extra, TFT_DARKGREY);
            m_clockDelayPrev = millis();
        }
        if (updateStocks) {
            // Update the stocks only if necessary
            for (int8_t i = 0; i < stockDisplays; i++) {
                int8_t displayIdx = startDisplay + i;
                int holdingIdx = m_holdingsDisplayFrom + i;
                if (holdingIdx >= 0 && holdingIdx < m_portfolio.getHoldingsCount()) {
                    ParqetHoldingDataModel &holding = m_portfolio.getHolding(holdingIdx);
                    displayStock(displayIdx, holding, TFT_BLACK, TFT_WHITE);
                } else {
                    clearScreen(displayIdx, TFT_BLACK);
                }
            }
            // In the next cycle, show the next set of stocks
            m_holdingsDisplayFrom += stockDisplays;
            if (m_holdingsDisplayFrom >= m_portfolio.getHoldingsCount()) {
                m_holdingsDisplayFrom = 0;
            }
            m_changed = false;
            m_cycleDelayPrev = millis();
        }
    }
    m_everDrawn = true;
}

void ParqetWidget::update(bool force) {
    Log.infoln("Update ParqetPortfolio");
    if (updatePortfolio(force) && m_everDrawn && m_showClock) {
        m_manager.setFont(DEFAULT_FONT);
        displayClock(0, TFT_BLACK, TFT_WHITE, "Updating", TFT_RED);
    }
}

String ParqetWidget::getTimeframe() {
    if (m_curMode >= 0 && m_curMode < PARQET_MODE_COUNT) {
        return m_modes[m_curMode];
    } else {
        return m_modes[0];
    }
}

String ParqetWidget::getPerfMeasure() {
    if (m_curPerfMeasure >= 0 && m_curPerfMeasure < PARQET_PERF_COUNT) {
        return m_perfMeasures[m_curPerfMeasure];
    } else {
        return m_perfMeasures[0];
    }
}

String ParqetWidget::getPerfChartMeasure() {
    if (m_curPerfChartMeasure >= 0 && m_curPerfChartMeasure < PARQET_PERF_CHART_COUNT) {
        return m_perfChartMeasures[m_curPerfChartMeasure];
    } else {
        return m_perfChartMeasures[0];
    }
}

ParqetDataModel &ParqetWidget::getPortfolio() {
    return m_portfolio;
}

bool ParqetWidget::updatePortfolio(bool highPriority) {
    PARQET_DEBUG_PRINT_MEM("Begin .updatePortfolio()");
    if (m_portfolioId.empty() || m_proxyUrl.empty()) {
        return false;
    }
    Log.infoln("Parqet: Update Portfolio %s", m_portfolioId.c_str());
    String httpRequestAddress = String(m_proxyUrl.c_str());
    httpRequestAddress += "?id=" + String(m_portfolioId.c_str()) + "&timeframe=" + getTimeframe() + "&perf=" + getPerfMeasure() + "&perfChart=" + getPerfChartMeasure();

    auto task = TaskFactory::createHttpGetTask(
        httpRequestAddress, [this](int httpCode, const String &response) {
            processResponse(httpCode, response);
        });

    if (!task) {
        Log.errorln("Failed to create parqet task");
        return false;
    }

    bool success = TaskManager::getInstance()->addTask(std::move(task), highPriority);
    if (!success) {
        Log.errorln("Failed to add parqet task");
        return false;
    }
    return true;
}

void ParqetWidget::processResponse(int httpCode, const String &response) {
    PARQET_DEBUG_PRINT_MEM("start processResponse()");
    PARQET_DEBUG_PRINT("HTTP %d, Size %d", httpCode, response.length());

    // Check for the returning code
    if (httpCode == 200) {
        // Parse response
        JsonDocument doc;

        PARQET_DEBUG_PRINT_MEM("Parsing portfolio JSON now...");
        DeserializationError error = deserializeJson(doc, response);
        PARQET_DEBUG_PRINT_MEM("after deserializeJson()");

        if (!error) {
            JsonArray holdings = doc["holdings"];
            // Initialize a new array (reserver one extra element for totals)
            auto *holdingArray = new ParqetHoldingDataModel[holdings.size() + 1];
            PARQET_DEBUG_PRINT_MEM("after new holdingArray");
            int count = 0;
            for (JsonVariant holding : holdings) {
                String type = holding["assetType"].as<String>();
                String id = holding["id"].as<String>();
                String name = holding["name"].as<String>();
                float purchasePrice = holding["priceStart"].as<float>();
                float purchaseValue = holding["valueStart"].as<float>();
                float currentPrice = holding["priceNow"].as<float>();
                float currentValue = holding["valueNow"].as<float>();
                float shares = holding["shares"].as<float>();
                float perf = holding["perf"].as<float>();
                String currency = holding["currency"].as<String>();
                if (currentValue > 0) {
                    ParqetHoldingDataModel h = ParqetHoldingDataModel();
                    h.setId(id);
                    h.setName(name);
                    h.setPurchasePrice(purchasePrice);
                    h.setPurchaseValue(purchaseValue);
                    h.setCurrentPrice(currentPrice);
                    h.setCurrentValue(currentValue);
                    h.setShares(shares);
                    h.setCurrency(currency);
                    h.setPerformance(perf);
                    holdingArray[count++] = h;
                }
            }
            // Add total
            if (m_showTotalScreen) {
                JsonVariant perf = doc["performance"];
                ParqetHoldingDataModel h = ParqetHoldingDataModel();
                h.setId("total");
                h.setName(i18n(t_pqTotal));
                h.setPurchasePrice(perf["valueStart"].as<float>());
                h.setPurchaseValue(perf["valueStart"].as<float>());
                h.setCurrentPrice(perf["valueNow"].as<float>());
                h.setCurrentValue(perf["valueNow"].as<float>());
                h.setPerformance(perf["perf"].as<float>());
                h.setShares(1);
                // AFAIK, the whole portfolio is shown in the same currency.
                // To avoid another HTTP request, we just use the currency of the first holding
                if (count > 0) {
                    h.setCurrency(holdingArray[0].getCurrency());
                }
                holdingArray[count++] = h;
            }
            PARQET_DEBUG_PRINT_MEM("pre setHoldings()");
            m_portfolio.setHoldings(holdingArray, count);
            PARQET_DEBUG_PRINT_MEM("after setHoldings()");
            JsonArray chart = doc["chart"];
            float *chartsArray = new float[chart.size()];
            count = 0;
            for (JsonVariant val : chart) {
                chartsArray[count++] = val.as<float>();
            }
            m_portfolio.setChartData(chartsArray, count);
            m_holdingsDisplayFrom = 0;
            m_changed = true;
            requestDraw();
        } else {
            // Handle JSON deserialization error
            Log.errorln("ParqetWidget deserializeJson() failed: %s", error.c_str());
        }
    } else {
        // Handle HTTP request error
        Log.errorln("ParqetWidget HTTP request failed, error: %d", httpCode);
    }

    PARQET_DEBUG_PRINT_MEM("Parqet portfolio update complete");
}

void ParqetWidget::clearScreen(int8_t displayIndex, int32_t background) {
    m_manager.selectScreen(displayIndex);
    m_manager.fillScreen(background);
}

void ParqetWidget::displayClock(int8_t displayIndex, uint32_t background, uint32_t color, String extra, uint32_t extraColor) {
    if (!m_time) {
        return;
    }
    m_manager.selectScreen(displayIndex);

    int clky = 105;

    m_manager.fillScreen(background);
    m_manager.setFontColor(color);
    m_manager.drawString(m_time->getDayAndMonth(), ScreenCenterX, clky + 60, 16, Align::MiddleCenter);

    m_manager.drawString(m_time->getHourPadded(), ScreenCenterX - 10, clky, 66, Align::MiddleRight);
    m_manager.drawString(m_time->getMinutePadded(), ScreenCenterX + 10, clky, 66, Align::MiddleLeft);
    m_manager.drawString(":", ScreenCenterX, clky, 66, Align::MiddleCenter);

    m_manager.fillRect(0, 0, 240, 50, extraColor);
    m_manager.setBackgroundColor(extraColor);
    m_manager.drawString(extra, ScreenCenterX, 27, 18, Align::MiddleCenter);

    m_manager.fillRect(0, 190, 240, 50, extraColor);
    int modeIdx = (m_curMode >= 0 && m_curMode < PARQET_MODE_COUNT) ? m_curMode : 0;
    const String timeframe = i18nStr(t_pqTimeframes, modeIdx);
    m_manager.drawString(timeframe, ScreenCenterX, 210, 16, Align::MiddleCenter);
}

void ParqetWidget::displayStock(int8_t displayIndex, ParqetHoldingDataModel &stock, uint32_t backgroundColor, uint32_t textColor) {
    PARQET_DEBUG_PRINT("displayStock(): display=%d, stock=%s", displayIndex, stock.getName().c_str());
    m_manager.selectScreen(displayIndex);
    m_manager.fillScreen(backgroundColor);
    m_manager.setFontColor(textColor);

    m_manager.drawString(stock.getCurrency(), ScreenCenterX, 27, 15, Align::MiddleCenter);
    if (stock.getId() != "total" || m_showTotalValue) {
        if (m_showValues) {
            m_manager.drawString(stock.getCurrentValue(2), ScreenCenterX, 58, 26, Align::MiddleCenter);
        } else {
            m_manager.drawString(stock.getCurrentPrice(2), ScreenCenterX, 58, 26, Align::MiddleCenter);
        }
    } else {
        m_manager.drawString(i18n(t_pqPortfolio), ScreenCenterX, 58, 26, Align::MiddleCenter);
    }

    if (m_showTotalChart && stock.getId() == "total" && m_portfolio.getChartDataCount() >= 7) {
        // total with chart (we only plot this when we have at least 7 data points)
        int chartDataCount = m_portfolio.getChartDataCount();
        float *chartData = m_portfolio.getChartData();
        float scale, minVal, maxVal, chartMinVal;
        int chartHeight = 83;
        int maxChartData = 200;
        int endLine = 171;
        int spaceInBetween = (maxChartData / chartDataCount) - 1;
        m_portfolio.getChartDataScale(chartHeight, scale, minVal, maxVal, chartMinVal);
        int zeroAtY = endLine + round(chartMinVal * scale);
        if (spaceInBetween < 0) {
            // More data points than horizontal chart pixels: map across maxChartData width cleanly
            int xOffset = (240 - maxChartData) / 2;
            for (int i = 0; i < chartDataCount; i++) {
                int x = xOffset + (i * (maxChartData - 1)) / (chartDataCount - 1);
                int y = zeroAtY - round(chartData[i] * scale);
                bool positive = chartData[i] >= 0;
                m_manager.drawLine(x, zeroAtY, x, y, positive ? TFT_DARKGREEN : TFT_RED);
            }
        } else {
            int xOffset = (240 - (spaceInBetween + 1) * (chartDataCount - 1)) / 2;
            for (int i = 0; i < chartDataCount; i++) {
                int x = (spaceInBetween + 1) * i + xOffset;
                int y = zeroAtY - round(chartData[i] * scale);
                bool positive = chartData[i] >= 0;
                if (spaceInBetween == 0) {
                    // Draw one line
                    m_manager.drawLine(x, zeroAtY, x, y, positive ? TFT_DARKGREEN : TFT_RED);
                } else if (spaceInBetween == 1) {
                    // Draw two lines
                    m_manager.drawLine(x, zeroAtY, x, y, positive ? TFT_DARKGREEN : TFT_RED);
                    m_manager.drawLine(x + 1, zeroAtY, x + 1, y, positive ? TFT_DARKGREEN : TFT_RED);
                } else {
                    // Draw rect
                    int myY = zeroAtY;
                    int h = y - zeroAtY;
                    if (h < 0) {
                        h *= -1;
                        myY -= h;
                    }
                    m_manager.fillRect(x - spaceInBetween / 2, myY, spaceInBetween, h, positive ? TFT_DARKGREEN : TFT_RED);
                }
            }
        }
        // display.drawLine(0, zeroAtY, 240, zeroAtY, TFT_WHITE);
        m_manager.fillRect(0, zeroAtY - 1, 240, 3, TFT_WHITE);
        int minAtY = zeroAtY - round(minVal * scale);
        int maxAtY = zeroAtY - round(maxVal * scale);
        // Serial.printf("min/max lines would be at %d/%d\n", minAtY, maxAtY);
        if (zeroAtY < minAtY - 15 || zeroAtY > minAtY) {
            // Show minVal if the zero line is not interfering
            m_manager.drawLine(0, minAtY, 240, minAtY, TFT_DARKGREY);
            m_manager.drawString(String(minVal) + "%", 25, minAtY, 11, Align::BottomLeft);
        }
        if (zeroAtY > maxAtY + 15 || zeroAtY < maxAtY) {
            // Show maxVal if the zero line is not interfering
            m_manager.drawLine(0, maxAtY, 240, maxAtY, TFT_DARKGREY);
            m_manager.drawString(String(maxVal) + "%", 25, maxAtY, 11, Align::TopLeft);
        }
    } else {
        // Draw stock data (multiline)
        String wrappedLines[MAX_WRAPPED_LINES];
        String dataValues = stock.getName();
        int yOffset = 100;
        int lineCount = Utils::getWrappedLines(wrappedLines, dataValues, 14);
        if (lineCount > PARQET_MAX_STOCKNAME_LINES) {
            lineCount = PARQET_MAX_STOCKNAME_LINES;
        }
        int height = 30;
        yOffset += (PARQET_MAX_STOCKNAME_LINES - lineCount) * height / 2;
        for (int i = 0; i < lineCount; i++) {
            // Lager font if we need less lines
            int fontSize = 17 + 6 / lineCount;
            m_manager.drawString(wrappedLines[i], 120, yOffset + (height * i), fontSize, Align::MiddleCenter);
        }
    }

    uint32_t stockColor = TFT_DARKGREY;
    if (stock.getPerformance() < 0) {
        stockColor = TFT_RED;
    } else if (stock.getPerformance() > 0) {
        stockColor = TFT_DARKGREEN;
    }

    m_manager.setFontColor(stockColor);
    m_manager.fillRect(0, 80, ScreenWidth, 5, stockColor);
    m_manager.fillRect(0, 176, ScreenWidth, 5, stockColor);
    m_manager.drawArc(120, 120, 120, 115, 0, 360, stockColor, backgroundColor);
    m_manager.drawString(stock.getPerformance(2) + "%", ScreenCenterX, 205, 22, Align::MiddleCenter);
}

String ParqetWidget::getName() {
    return "Parqet";
}
