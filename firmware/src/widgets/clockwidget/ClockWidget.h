#ifndef CLOCKWIDGET_H
#define CLOCKWIDGET_H

#include "GlobalTime.h"
#include "Widget.h"
#include "config_helper.h"
#include "nixie.h"

#ifndef CLOCK_NIXIE_COLOR
    #define CLOCK_NIXIE_COLOR 0
#endif

#ifndef USE_CLOCK_CUSTOM
    #define USE_CLOCK_CUSTOM 0 // no custom clocks by default
#endif
#if USE_CLOCK_CUSTOM > 10
    #error "USE_CLOCK_CUSTOM cannot exceed 10"
#endif

#ifndef CLOCK_FONT
    #define CLOCK_FONT DSEG7
#endif

#ifndef CLOCK_FONT_SIZE
    #define CLOCK_FONT_SIZE 200
#endif

// Some fonts are not really centered, use this to compensate
#ifndef CLOCK_OFFSET_X_DIGITS
    #define CLOCK_OFFSET_X_DIGITS -10
#endif

#ifndef CLOCK_OFFSET_X_COLON
    #define CLOCK_OFFSET_X_COLON 0
#endif

// Not all digits in DSEG7/14 are aligned identically, therefore we need to offset them
#ifndef CLOCK_DIGITS_OFFSET
    #define CLOCK_DIGITS_OFFSET \
        {                       \
            {0, 0}, {1, -5}, {0, 0}, {1, 0}, {0, -5}, {0, 0}, {0, 0}, {0, -5}, {0, 0}, {0, 0}}
// Use zero offset for other fonts (or adjust)
// #define CLOCK_DIGITS_OFFSET { {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0} }
#endif

#ifndef CLOCK_COLOR
    #define CLOCK_COLOR FOREGROUND_COLOR
#endif

#ifndef CLOCK_SHADOW_COLOR
    #define CLOCK_SHADOW_COLOR BG_COLOR
#endif

#ifndef CLOCK_SHADOWING
    #define CLOCK_SHADOWING SHADOWING
#endif

#ifndef DEFAULT_CLOCK
    #define DEFAULT_CLOCK ClockType::NORMAL
#endif

struct DigitOffset {
    int x;
    int y;
};

enum class ClockType {
    NORMAL = 0,
    NIXIE = 1,
    ANALOG_DIAL = 2,
    CUSTOM0 = 3,
    CUSTOM1 = 4,
    CUSTOM2 = 5,
    CUSTOM3 = 6,
    CUSTOM4 = 7,
    CUSTOM5 = 8,
    CUSTOM6 = 9,
    CUSTOM7 = 10,
    CUSTOM8 = 11,
    CUSTOM9 = 12
};

#define CLOCK_TYPE_NUM 13

class ClockWidget : public Widget {
public:
    ClockWidget(ScreenManager &manager, ConfigManager &config);
    ~ClockWidget() override;
    void setup() override;
    void update(bool force = false) override;
    void draw(bool force = false) override;
    String getName() override;

private:
    // The middle orb exclusively owns the colon, seconds tick, and AM/PM indicator.
    static constexpr int SCREEN_MIDDLE = 2;

    void addConfigToManager();
    void changeFormat();
    void displayColon();
    void displayDigit(int displayIndex, const String &lastDigit, const String &digit, uint32_t color, bool shadowing);
    void displayDigit(int displayIndex, const String &lastDigit, const String &digit, uint32_t color);
    void displaySeconds(int displayIndex, int seconds, int color);
    void displayAmPm(String &amPm, uint32_t color);
    DigitOffset getOffsetForDigit(const String &digit);
    void displayDigitImage(int displayIndex, const String &digit);
    void displayNixie(int displayIndex, uint8_t index);
    void displayCustom(int displayIndex, uint8_t clockNumber, uint8_t index);
    void displayClockGraphics(int displayIndex, const byte *clockArray[12][2], uint8_t index, int colorOverride);
    void changeClockType();
    bool isValidClockType(int clockType);
    bool isCustomClock(int clockType);
    void drawAnalogClock(bool force);
    void drawAnalogFaceTicks();

    int m_type = (int) DEFAULT_CLOCK;

    int m_format = CLOCK_FORMAT;
    bool m_showSecondTicks = SHOW_SECOND_TICKS;
    int m_fgColor = CLOCK_COLOR;
    int m_shadowColor = CLOCK_SHADOW_COLOR;
    bool m_shadowing = CLOCK_SHADOWING;
    int m_overrideNixieColor = CLOCK_NIXIE_COLOR;

    // Colors for CustomClocks
    int m_customTickColor[10]{TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE};
    int m_customOverrideColor[10]{0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    bool m_customEnabled[10]{false, false, false, false, false, false, false, false, false, false};

// Sample the cached global time and redraw at 10Hz so seconds are never skipped
// and the NORMAL clock colon blinks smoothly at 500ms.
#ifndef CLOCK_UPDATE_DELAY
    #define CLOCK_UPDATE_DELAY TimeFrequency::OneHundredMilliseconds
#endif

#ifndef CLOCK_DRAW_DELAY
    #define CLOCK_DRAW_DELAY TimeFrequency::OneHundredMilliseconds
#endif

    WidgetTimer &m_drawTimer;
    WidgetTimer &m_updateTimer;

    // Colon blink (NORMAL clock): 500ms on / 500ms off driven by millis()
    unsigned long m_colonBlinkInterval = 500;
    unsigned long m_colonBlinkPrev = 0;
    bool m_colonVisible = true;

    int m_minuteSingle{0};
    int m_hourSingle{0};
    int m_secondSingle{0};

    int m_lastMinuteSingle{-1};
    int m_lastHourSingle{-1};
    int m_lastSecondSingle{-1};

    // Analog clock incremental hand state
    int16_t m_analogPrevHx = 120;
    int16_t m_analogPrevHy = 120;
    int16_t m_analogPrevMx = 120;
    int16_t m_analogPrevMy = 120;
    int16_t m_analogPrevSx = 120;
    int16_t m_analogPrevSy = 120;
    int16_t m_analogPrevSbx = 120;
    int16_t m_analogPrevSby = 120;
    bool m_analogHasHands = false;
    int m_analogLastDay = -1;
    int m_analogLastMin = -1;

    // Digits
    String m_display1Digit;
    String m_lastDisplay1Digit{""};
    String m_display2Digit;
    String m_lastDisplay2Digit{""};
    // Display 3 is :
    String m_display4Digit;
    String m_lastDisplay4Digit{""};
    String m_display5Digit;
    String m_lastDisplay5Digit{""};

    String m_amPm;
    String m_lastAmPm{""};

    DigitOffset m_digitOffsets[10] = CLOCK_DIGITS_OFFSET;
};
#endif // CLOCKWIDGET_H
