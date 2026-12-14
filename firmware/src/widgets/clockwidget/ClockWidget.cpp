#include "ClockWidget.h"
#include "ArduinoLog.h"
#include "ClockTranslations.h"
#include <cmath>

ClockWidget::ClockWidget(ScreenManager &manager, ConfigManager &config)
    : Widget(manager, config),
      m_drawTimer(addDrawRefreshFrequency(CLOCK_DRAW_DELAY)),
      m_updateTimer(addUpdateRefreshFrequency(CLOCK_UPDATE_DELAY)) {
    m_enabled = true;
    addConfigToManager();
    addButtonAction(BUTTON_OK, BTN_SHORT, "Clock Style", [this]() { changeClockType(); });
    addButtonAction(BUTTON_OK, BTN_MEDIUM, "Time Format", [this]() { changeFormat(); });
}

ClockWidget::~ClockWidget() {
}

void ClockWidget::addConfigToManager() {
    m_config.addConfigBool("ClockWidget", "clockEnabled", &m_enabled, t_enableWidget);
    String optClockType[3 + USE_CLOCK_CUSTOM] = {
        i18nStr(t_clockNormal),
        i18nStr(t_clockNixie),
        i18nStr(t_clockAnalog)};
    if (!USE_CLOCK_NIXIE)
        optClockType[(int) ClockType::NIXIE] += i18nStr(t_clockNotAvailable);
    for (int i = 0; i < USE_CLOCK_CUSTOM; i++) {
        optClockType[(int) ClockType::CUSTOM0 + i] = i18nStr(t_clockCustom) + " " + String(i);
    }
    m_config.addConfigComboBox("ClockWidget", "defaultType", &m_type, optClockType, 3 + USE_CLOCK_CUSTOM, t_clockDefaultType);
#if USE_CLOCK_CUSTOM > 0
    // Get enabled setting here to know which clocks are valid,
    // because we did not add the config key for it yet (this happens some lines below)
    for (int i = 0; i < USE_CLOCK_CUSTOM; i++) {
        String enKey = String("clkCust") + String(i) + "en";
        m_customEnabled[i] = m_config.getConfigBool(enKey.c_str(), m_customEnabled[i]);
    }
#endif
    if (!isValidClockType(m_type)) {
        // Invalid Clock Type
        m_type = (int) ClockType::NORMAL;
    }
    m_config.addConfigComboBox("ClockWidget", "clockFormat", &m_format, t_clockFormats, t_clockFormat);
    m_config.addConfigBool("ClockWidget", "showSecondTicks", &m_showSecondTicks, t_clockShowSecondTicks, true);
    m_config.addConfigColor("ClockWidget", "clkColor", &m_fgColor, t_clockColor, true);
    m_config.addConfigBool("ClockWidget", "clkShadowing", &m_shadowing, t_clockShadowing, true);
    m_config.addConfigColor("ClockWidget", "clkShColor", &m_shadowColor, t_clockShadowColor, true);
#if USE_CLOCK_NIXIE > 0
    m_config.addConfigColor("ClockWidget", "clkNixieColor", &m_overrideNixieColor, t_clockOverrideNixieColor, true);
#endif
#if USE_CLOCK_CUSTOM > 0
    for (int i = 0; i < USE_CLOCK_CUSTOM; i++) {
        // We allocate some char buffers here (for the WebPortal GUI) that will never be released
        // but it should not be a problem because this is only done once after boot
        const char *enKey = strdup((String("clkCust") + String(i) + "en").c_str());
        const char *enDesc = strdup((i18nStr(t_clockCustom) + " " + String(i) + ": " + i18n(t_clockEnable)).c_str());
        m_config.addConfigBool("ClockWidget", enKey, &m_customEnabled[i], enDesc, true);
        const char *tickKey = strdup((String("clkCust") + String(i) + "tckCol").c_str());
        const char *tickDesc = strdup((i18nStr(t_clockCustom) + " " + String(i) + ": " + i18nStr(t_clockSecondsTickColor)).c_str());
        m_config.addConfigColor("ClockWidget", tickKey, &m_customTickColor[i], tickDesc, true);
        const char *overrideKey = strdup((String("clkCust") + String(i) + "ovrCol").c_str());
        const char *overrideDesc = strdup((i18nStr(t_clockCustom) + " " + String(i) + ": " + i18nStr(t_clockOverrideColor)).c_str());
        m_config.addConfigColor("ClockWidget", overrideKey, &m_customOverrideColor[i], overrideDesc, true);
    }
#endif
}

void ClockWidget::setup() {
    m_lastDisplay1Digit = "";
    m_lastDisplay2Digit = "";
    m_lastDisplay4Digit = "";
    m_lastDisplay5Digit = "";
    m_lastHourSingle = -1;
    m_lastMinuteSingle = -1;
    m_lastSecondSingle = -1;
    m_lastAmPm = "";
    m_colonVisible = true;
    m_colonBlinkPrev = millis();
    m_analogHasHands = false;
    m_analogLastDay = -1;
    m_analogLastMin = -1;
    update(false); // Refresh cached digits immediately so switching back never flashes stale time
}

void ClockWidget::draw(bool force) {
    if (m_type == (int) ClockType::ANALOG_DIAL) {
        drawAnalogClock(force);
        return;
    }

    m_manager.setFont(CLOCK_FONT);

    if (m_lastDisplay1Digit != m_display1Digit || force) {
        displayDigit(0, m_lastDisplay1Digit, m_display1Digit, m_fgColor);
        m_lastDisplay1Digit = m_display1Digit;
    }
    if (m_lastDisplay2Digit != m_display2Digit || force) {
        displayDigit(1, m_lastDisplay2Digit, m_display2Digit, m_fgColor);
        m_lastDisplay2Digit = m_display2Digit;
    }
    if (m_lastDisplay4Digit != m_display4Digit || force) {
        displayDigit(3, m_lastDisplay4Digit, m_display4Digit, m_fgColor);
        m_lastDisplay4Digit = m_display4Digit;
    }
    if (m_lastDisplay5Digit != m_display5Digit || force) {
        displayDigit(4, m_lastDisplay5Digit, m_display5Digit, m_fgColor);
        m_lastDisplay5Digit = m_display5Digit;
    }

    if (m_type == (int) ClockType::NORMAL) {
        // Stable 500ms on / 500ms off colon blink driven by millis()
        uint32_t now = millis();
        if (force) {
            m_colonVisible = true;
            m_colonBlinkPrev = now;
            displayColon();
        } else {
            uint32_t elapsed = now - static_cast<uint32_t>(m_colonBlinkPrev);
            if (elapsed >= m_colonBlinkInterval) {
                uint32_t periods = elapsed / m_colonBlinkInterval;
                m_colonBlinkPrev += m_colonBlinkInterval * periods;
                if (periods % 2 == 1) {
                    m_colonVisible = !m_colonVisible;
                }
                displayColon();
            }
        }
    } else if (m_secondSingle != m_lastSecondSingle || force) {
        // NIXIE/custom clocks: keep 1s cadence for full-screen JPG colons
        if (m_secondSingle % 2 == 0) {
            displayDigit(SCREEN_MIDDLE, "", ":", m_fgColor, false);
        } else {
            displayDigit(SCREEN_MIDDLE, "", ":", m_shadowColor, false);
        }
    }

    if (m_secondSingle != m_lastSecondSingle || force) {
        if (m_showSecondTicks) {
            if (!isCustomClock(m_type) && m_lastSecondSingle >= 0) {
                // not a custom clock -> clear background
                displaySeconds(SCREEN_MIDDLE, m_lastSecondSingle, TFT_BLACK);
            }
            displaySeconds(SCREEN_MIDDLE, m_secondSingle, m_fgColor);
        }
        m_lastSecondSingle = m_secondSingle;
    }

    if (m_type == (int) ClockType::NORMAL && m_format == CLOCK_FORMAT_12_HOUR_AMPM) {
        if (m_amPm != m_lastAmPm || force) {
            if (!m_lastAmPm.isEmpty() && m_amPm != m_lastAmPm) {
                // Clear old AM/PM
                displayAmPm(m_lastAmPm, TFT_BLACK);
            }
            displayAmPm(m_amPm, m_fgColor);
            m_lastAmPm = m_amPm;
        }
    }
}

void ClockWidget::displayColon() {
    displayDigit(SCREEN_MIDDLE, "", ":", m_colonVisible ? m_fgColor : m_shadowColor, false);
}

void ClockWidget::displayAmPm(String &amPm, uint32_t color) {
    m_manager.selectScreen(SCREEN_MIDDLE);
    m_manager.setFontColor(color, TFT_BLACK);
    // Workaround for 12h AM/PM problem
    // The colon is slightly offset and that's a problem because to remove them, we paint over them
    // I think this is related to the TTF cache
    // The problem disappears if we reload the font here
    if (CLOCK_FONT == TTF_Font::DSEG7) {
        // We set a new font anyway
        m_manager.setFont(TTF_Font::DSEG14);
    } else {
        // Force reloading the font
        m_manager.setFont(TTF_Font::NONE);
        m_manager.setFont(CLOCK_FONT);
    }
    m_manager.drawString(amPm, SCREEN_SIZE / 5 * 4, SCREEN_SIZE / 2, 25, Align::MiddleCenter);
}

void ClockWidget::update(bool force) {

    GlobalTime *time = GlobalTime::getInstance();
    if (force) {
        time->updateTime(true);
    }

    m_hourSingle = time->getHour();
    m_minuteSingle = time->getMinute();
    m_secondSingle = time->getSecond();
    m_amPm = time->isPM() ? "PM" : "AM";

    if (m_lastHourSingle != m_hourSingle || force) {
        if (m_hourSingle < 10) {
            if (m_format == CLOCK_FORMAT_24_HOUR) {
                m_display1Digit = "0";
            } else {
                m_display1Digit = " ";
            }
        } else {
            m_display1Digit = int(m_hourSingle / 10);
        }
        m_display2Digit = m_hourSingle % 10;

        m_lastHourSingle = m_hourSingle;
    }

    if (m_lastMinuteSingle != m_minuteSingle || force) {
        String currentMinutePadded = String(m_minuteSingle).length() == 1 ? "0" + String(m_minuteSingle) : String(m_minuteSingle);

        m_display4Digit = currentMinutePadded.substring(0, 1);
        m_display5Digit = currentMinutePadded.substring(1, 2);

        m_lastMinuteSingle = m_minuteSingle;
    }
}

void ClockWidget::changeFormat() {
    GlobalTime *time = GlobalTime::getInstance();
    m_format++;
    if (m_type == (int) ClockType::NORMAL) {
        if (m_format > 2)
            m_format = 0;
    } else if (m_format > 1)
        m_format = 0;
    time->setFormat24Hour(m_format == CLOCK_FORMAT_24_HOUR);
    m_manager.clearAllScreens();
    update(true);
    draw(true);
}

bool ClockWidget::isCustomClock(int clockType) {
    return (clockType >= (int) ClockType::CUSTOM0 && clockType <= (int) ClockType::CUSTOM9);
}

bool ClockWidget::isValidClockType(int clockType) {
    if (clockType == (int) ClockType::NORMAL || clockType == (int) ClockType::ANALOG_DIAL)
        return true; // Always enabled
    else if (clockType == (int) ClockType::NIXIE)
        return USE_CLOCK_NIXIE > 0;
    else if (isCustomClock(clockType)) {
        int customClockNumber = clockType - (int) ClockType::CUSTOM0;
        return USE_CLOCK_CUSTOM > customClockNumber && m_customEnabled[customClockNumber];
    } else
        return false;
}

void ClockWidget::changeClockType() {
    m_type++;
    if (m_type >= CLOCK_TYPE_NUM) {
        m_type = 0;
    }
    if (!isValidClockType(m_type)) {
        // Call recursively until a valid clock type is found
        changeClockType();
    } else {
        m_analogHasHands = false;
        m_analogLastDay = -1;
        m_analogLastMin = -1;
        m_manager.clearAllScreens();
        draw(true);
    }
}

void ClockWidget::drawAnalogFaceTicks() {
    constexpr int cx = 120;
    constexpr int cy = 120;
    uint16_t majorCol = m_fgColor;
    uint16_t minorCol = m_manager.color565(120, 130, 145);
    for (int i = 0; i < 12; i++) {
        float rad = static_cast<float>(i) * (3.14159265f / 6.0f);
        float s = sinf(rad);
        float c = cosf(rad);
        bool major = (i % 3 == 0);
        int rIn = major ? 90 : 98;
        int rOut = 109;
        int x1 = cx + static_cast<int>(roundf(s * rIn));
        int y1 = cy - static_cast<int>(roundf(c * rIn));
        int x2 = cx + static_cast<int>(roundf(s * rOut));
        int y2 = cy - static_cast<int>(roundf(c * rOut));
        m_manager.drawLine(x1, y1, x2, y2, major ? majorCol : minorCol);
        if (major) {
            int px = (i == 0 || i == 6) ? 1 : 0;
            int py = (i == 3 || i == 9) ? 1 : 0;
            m_manager.drawLine(x1 + px, y1 + py, x2 + px, y2 + py, majorCol);
            m_manager.drawLine(x1 - px, y1 - py, x2 - px, y2 - py, majorCol);
        }
    }
}

void ClockWidget::drawAnalogClock(bool force) {
    constexpr int cx = 120;
    constexpr int cy = 120;
    GlobalTime *time = GlobalTime::getInstance();

    int curDay = time->getDay();
    int curMin = m_minuteSingle;
    int curSec = m_secondSingle;
    int curHour24 = time->getHour24();

    if (force) {
        m_analogHasHands = false;
        m_analogLastDay = -1;
        m_analogLastMin = -1;
    }

    // Orbs 0 & 1: Weekday and Date (redraw only on force or day rollover)
    if (force || curDay != m_analogLastDay) {
        m_analogLastDay = curDay;
        uint16_t ringCol = m_manager.color565(40, 48, 62);
        m_manager.setFont(DEFAULT_FONT);

        // Orb 0: Weekday
        m_manager.selectScreen(0);
        m_manager.fillScreen(TFT_BLACK);
        m_manager.drawSmoothArc(cx, cy, 116, 113, 0, 360, ringCol, TFT_BLACK, false);
        String wd = time->getWeekday();
        wd.toUpperCase();
        m_manager.setFontColor(m_fgColor, TFT_BLACK);
        m_manager.drawFittedString(wd, cx, cy, 175, 42, Align::MiddleCenter);

        // Orb 1: Month + Day
        m_manager.selectScreen(1);
        m_manager.fillScreen(TFT_BLACK);
        m_manager.drawSmoothArc(cx, cy, 116, 113, 0, 360, ringCol, TFT_BLACK, false);
        String mon = time->getMonthName();
        if (mon.length() > 3) {
            mon = mon.substring(0, 3);
        }
        mon.toUpperCase();
        m_manager.setFontColor(m_manager.color565(150, 165, 185), TFT_BLACK);
        m_manager.drawFittedString(mon, cx, cy - 34, 150, 28, Align::MiddleCenter);
        m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
        m_manager.drawFittedString(String(curDay), cx, cy + 24, 150, 68, Align::MiddleCenter);

        // Orb 4: Year
        m_manager.selectScreen(4);
        m_manager.fillScreen(TFT_BLACK);
        m_manager.drawSmoothArc(cx, cy, 116, 113, 0, 360, ringCol, TFT_BLACK, false);
        m_manager.setFontColor(m_manager.color565(170, 180, 195), TFT_BLACK);
        m_manager.drawFittedString(String(time->getYear()), cx, cy, 165, 44, Align::MiddleCenter);
    }

    // Orb 3: Compact digital HH:MM + AM/PM readout (redraw only on force or minute change)
    if (force || curMin != m_analogLastMin) {
        m_analogLastMin = curMin;
        uint16_t ringCol = m_manager.color565(40, 48, 62);
        m_manager.selectScreen(3);
        m_manager.fillScreen(TFT_BLACK);
        m_manager.drawSmoothArc(cx, cy, 116, 113, 0, 360, ringCol, TFT_BLACK, false);
        m_manager.setFont(DEFAULT_FONT);
        String hhmm = time->getTime();
        m_manager.setFontColor(TFT_WHITE, TFT_BLACK);
        m_manager.drawFittedString(hhmm, cx, (m_format == CLOCK_FORMAT_24_HOUR) ? cy : (cy - 14), 180, 52, Align::MiddleCenter);
        if (m_format != CLOCK_FORMAT_24_HOUR) {
            m_manager.setFontColor(m_fgColor, TFT_BLACK);
            m_manager.drawFittedString(m_amPm, cx, cy + 44, 110, 26, Align::MiddleCenter);
        }
    }

    // Orb 2: Analog clock face (redraw hands once per second or on force)
    if (!force && curSec == m_lastSecondSingle) {
        return;
    }
    m_lastSecondSingle = curSec;

    m_manager.selectScreen(SCREEN_MIDDLE);
    if (force) {
        m_manager.fillScreen(TFT_BLACK);
        m_manager.drawSmoothArc(cx, cy, 117, 113, 0, 360, m_manager.color565(70, 82, 100), TFT_BLACK, false);
        drawAnalogFaceTicks();
    }

    auto drawThickHand = [&](int16_t x0, int16_t y0, int16_t x1, int16_t y1, int halfW, uint16_t col) {
        m_manager.drawLine(x0, y0, x1, y1, col);
        for (int d = 1; d <= halfW; d++) {
            m_manager.drawLine(x0 + d, y0, x1 + d, y1, col);
            m_manager.drawLine(x0 - d, y0, x1 - d, y1, col);
            m_manager.drawLine(x0, y0 + d, x1, y1 + d, col);
            m_manager.drawLine(x0, y0 - d, x1, y1 - d, col);
        }
    };

    // Erase previous hands cleanly
    if (m_analogHasHands) {
        drawThickHand(cx, cy, m_analogPrevHx, m_analogPrevHy, 2, TFT_BLACK);
        drawThickHand(cx, cy, m_analogPrevMx, m_analogPrevMy, 1, TFT_BLACK);
        m_manager.drawLine(m_analogPrevSbx, m_analogPrevSby, m_analogPrevSx, m_analogPrevSy, TFT_BLACK);
        drawAnalogFaceTicks();
    }

    // Compute hand angles (0 rad = 12 o'clock, clockwise)
    float secRad = static_cast<float>(curSec) * (3.14159265f / 30.0f);
    float minRad = (static_cast<float>(curMin) + static_cast<float>(curSec) / 60.0f) * (3.14159265f / 30.0f);
    float hrRad = (static_cast<float>(curHour24 % 12) + static_cast<float>(curMin) / 60.0f) * (3.14159265f / 6.0f);

    int16_t hx = cx + static_cast<int16_t>(roundf(sinf(hrRad) * 56.0f));
    int16_t hy = cy - static_cast<int16_t>(roundf(cosf(hrRad) * 56.0f));
    int16_t mx = cx + static_cast<int16_t>(roundf(sinf(minRad) * 84.0f));
    int16_t my = cy - static_cast<int16_t>(roundf(cosf(minRad) * 84.0f));
    int16_t sx = cx + static_cast<int16_t>(roundf(sinf(secRad) * 94.0f));
    int16_t sy = cy - static_cast<int16_t>(roundf(cosf(secRad) * 94.0f));
    int16_t sbx = cx - static_cast<int16_t>(roundf(sinf(secRad) * 18.0f));
    int16_t sby = cy + static_cast<int16_t>(roundf(cosf(secRad) * 18.0f));

    uint16_t secCol = m_manager.color565(255, 72, 64);
    drawThickHand(cx, cy, hx, hy, 2, m_fgColor);
    drawThickHand(cx, cy, mx, my, 1, TFT_WHITE);
    if (m_showSecondTicks) {
        m_manager.drawLine(sbx, sby, sx, sy, secCol);
    }
    m_manager.fillCircle(cx, cy, 6, m_fgColor);
    m_manager.fillCircle(cx, cy, 3, secCol);

    m_analogPrevHx = hx;
    m_analogPrevHy = hy;
    m_analogPrevMx = mx;
    m_analogPrevMy = my;
    m_analogPrevSx = sx;
    m_analogPrevSy = sy;
    m_analogPrevSbx = sbx;
    m_analogPrevSby = sby;
    m_analogHasHands = true;
}

DigitOffset ClockWidget::getOffsetForDigit(const String &digit) {
    if (digit.length() > 0) {
        char c = digit.charAt(0);
        if (c >= '0' && c <= '9') {
            // get digit offsets
            return m_digitOffsets[c - '0'];
        }
    }
    // not a valid digit
    return {0, 0};
}

void ClockWidget::displayDigit(int displayIndex, const String &lastDigit, const String &digit, uint32_t color, bool shadowing) {
    if (displayIndex < 0 || displayIndex >= NUM_SCREENS) {
        return;
    }
    uint32_t start = millis();
    if (m_type == (int) ClockType::NIXIE || isCustomClock(m_type)) {
        if (digit == ":" && color == m_shadowColor) {
            // Show colon off
            displayDigitImage(displayIndex, " ");
        } else {
            displayDigitImage(displayIndex, digit);
        }
    } else {
        // Normal clock
        int fontSize = CLOCK_FONT_SIZE;
        char c = digit.charAt(0);
        bool isDigit = c >= '0' && c <= '9' || c == ' ';
        int defaultX = SCREEN_SIZE / 2 + (isDigit ? CLOCK_OFFSET_X_DIGITS : CLOCK_OFFSET_X_COLON);
        int defaultY = SCREEN_SIZE / 2;
        DigitOffset digitOffset = getOffsetForDigit(digit);
        DigitOffset lastDigitOffset = getOffsetForDigit(lastDigit);
        m_manager.selectScreen(displayIndex);
        if (shadowing) {
            if (lastDigit.length() > 0 && (lastDigitOffset.x != 0 || lastDigitOffset.y != 0)) {
                // Clear offset previous digit so pixels outside the shadow glyph don't ghost
                m_manager.setFontColor(TFT_BLACK, TFT_BLACK);
                m_manager.drawString(lastDigit, defaultX + lastDigitOffset.x, defaultY + lastDigitOffset.y, fontSize, Align::MiddleCenter);
            }
            m_manager.setFontColor(m_shadowColor, TFT_BLACK);
            if (CLOCK_FONT == DSEG14) {
                // DSEG14 (from DSEGstended) uses # to fill all segments
                m_manager.drawString("#", defaultX, defaultY, fontSize, Align::MiddleCenter);
            } else if (CLOCK_FONT == DSEG7) {
                // DESG7 uses 8 to fill all segments
                m_manager.drawString("8", defaultX, defaultY, fontSize, Align::MiddleCenter);
            } else {
                // Other fonts can't be shadowed
                m_manager.setFontColor(TFT_BLACK, TFT_BLACK);
                m_manager.drawString(lastDigit, defaultX + lastDigitOffset.x, defaultY + lastDigitOffset.y, fontSize, Align::MiddleCenter);
            }
        } else {
            m_manager.setFontColor(TFT_BLACK, TFT_BLACK);
            m_manager.drawString(lastDigit, defaultX + lastDigitOffset.x, defaultY + lastDigitOffset.y, fontSize, Align::MiddleCenter);
        }
        m_manager.setFontColor(color, TFT_BLACK);
        m_manager.drawString(digit, defaultX + digitOffset.x, defaultY + digitOffset.y, fontSize, Align::MiddleCenter);
    }
    uint32_t end = millis();
#ifdef CLOCK_DEBUG
    Log.infoln("displayDigit(%s) took %dms", digit.c_str(), end - start);
#endif
}

void ClockWidget::displayDigit(int displayIndex, const String &lastDigit, const String &digit, uint32_t color) {
    displayDigit(displayIndex, lastDigit, digit, color, m_shadowing);
}

void ClockWidget::displaySeconds(int displayIndex, int seconds, int color) {
    if (displayIndex != SCREEN_MIDDLE || seconds < 0 || seconds > 59) {
        return;
    }
    if (color != m_fgColor && m_type != (int) ClockType::NORMAL) {
        // ignore clear tick (we draw the whole image anyway)
        return;
    }
    if (m_type == (int) ClockType::NIXIE) {
        if (m_overrideNixieColor != TFT_BLACK) {
            // Selected override color for nixie
            color = m_overrideNixieColor;
        } else {
            // Special color (orange) for nixie
            color = 0xfd40;
        }
    } else if (isCustomClock(m_type)) {
        int customIndex = m_type - (int) ClockType::CUSTOM0;
        color = (customIndex >= 0 && customIndex < 10) ? m_customTickColor[customIndex] : TFT_WHITE;
    }
    m_manager.selectScreen(displayIndex);
    int startA = ((seconds * 6) + 180 - 3) % 360;
    int endA = ((seconds * 6) + 180 + 3) % 360;
    m_manager.drawSmoothArc(SCREEN_SIZE / 2, SCREEN_SIZE / 2, 120, 110, startA, endA, color, TFT_BLACK);
}

void ClockWidget::displayDigitImage(int displayIndex, const String &digit) {
    if (digit.length() != 1) {
        return;
    }
    char c = digit.charAt(0);
    uint8_t index;
    if (c == ' ')
        index = 10;
    else if (c == ':')
        index = 11;
    else if (c >= '0' && c <= '9')
        index = c - '0';
    else
        return;
    if (m_type == (int) ClockType::NIXIE) {
        displayNixie(displayIndex, index);
    } else if (isCustomClock(m_type)) {
        displayCustom(displayIndex, m_type - (int) ClockType::CUSTOM0, index);
    }
}

void ClockWidget::displayNixie(int displayIndex, uint8_t index) {
#if USE_CLOCK_NIXIE == NIXIE_HOLES || USE_CLOCK_NIXIE == NIXIE_NOHOLES
    displayClockGraphics(displayIndex, clock_nixie, index, m_overrideNixieColor);
#endif
}

void ClockWidget::displayCustom(int displayIndex, uint8_t clockNumber, uint8_t index) {
#if USE_CLOCK_CUSTOM > 0
    if (clockNumber >= 10) {
        return;
    }
    int ovrColor = m_customOverrideColor[clockNumber];
    m_manager.selectScreen(displayIndex);
    String name = "/CustomClock" + String(clockNumber) + "/" + String(index) + ".jpg";
    JRESULT res = m_manager.drawFsJpg(0, 0, name.c_str(), 1, ovrColor);
    if (res != JDR_OK) {
        Log.warningln("ClockWidget failed to draw %s (err=%d)", name.c_str(), res);
    }
#endif
}

void ClockWidget::displayClockGraphics(int displayIndex, const byte *clockArray[12][2], uint8_t index, int colorOverride) {
    m_manager.selectScreen(displayIndex);
    const byte *start = clockArray[index][0];
    const byte *end = clockArray[index][1];
    JRESULT res = m_manager.drawJpg(0, 0, start, end - start, 1, colorOverride);
    if (res != JDR_OK) {
        Log.warningln("ClockWidget failed to draw embedded clock graphic %u (err=%d)", index, res);
    }
}

String ClockWidget::getName() {
    return "Clock";
}
