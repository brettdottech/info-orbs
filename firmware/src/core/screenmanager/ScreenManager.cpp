#include "ScreenManager.h"
#include "ConfigManager.h"
#include "GlobalResources.h"
#include "Utils.h"
#include <Arduino.h>
#include <ArduinoLog.h>
#include <LittleFS.h>

ScreenManager *ScreenManager::instance = nullptr;

namespace {
    class ScopedScreenFontLock {
    public:
        ScopedScreenFontLock() {
            if (drawTlsMutex != nullptr) {
                m_locked = (xSemaphoreTakeRecursive(drawTlsMutex, pdMS_TO_TICKS(5000)) == pdTRUE);
            }
        }
        ~ScopedScreenFontLock() {
            if (m_locked && drawTlsMutex != nullptr) {
                xSemaphoreGiveRecursive(drawTlsMutex);
            }
        }

    private:
        bool m_locked = false;
    };
} // namespace

ScreenManager::ScreenManager(TFT_eSPI &tft) : m_tft(tft) {

    for (int i = 0; i < NUM_SCREENS; i++) {
        pinMode(m_screen_cs[i], OUTPUT);
        digitalWrite(m_screen_cs[i], LOW);
    }

    m_tft.init();
    int orbRotation = ConfigManager::getInstance()->getConfigInt("orbRotation", ORB_ROTATION);
    m_rotateDisplays = (orbRotation == 1 || orbRotation == 2);
    m_tft.setRotation(orbRotation);
    m_tft.fillScreen(TFT_WHITE);
    m_tft.setTextDatum(MC_DATUM);
    reset();

    // Init TJpg_Decode
    TJpgDec.setSwapBytes(true); // JPEG rendering setup
    TJpgDec.setJpgScale(1);
    TJpgDec.setCallback(tftOutput);

    // I'm not sure which cache size is actually good.
    // It's a tradeoff between memory consumption and render speed.
    // Needs more testing to find the sweet spot.
    m_render.setCacheSize(4, 4, 4096);
    setFont(DEFAULT_FONT);
    m_render.setDrawer(m_tft);

    Log.noticeln("ScreenManager initialized");
    Log.noticeln("TFT_MOSI: %d", TFT_MOSI);
    Log.noticeln("TFT_MISO: %d", TFT_MISO);
    Log.noticeln("TFT_SCLK: %d", TFT_SCLK);
    Log.noticeln("TFT_CS: %d", TFT_CS);
    Log.noticeln("TFT_DC: %d", TFT_DC);
    Log.noticeln("TFT_RST: %d", TFT_RST);
    Log.noticeln("SCREEN_1_CS: %d", SCREEN_1_CS);
    Log.noticeln("SCREEN_2_CS: %d", SCREEN_2_CS);
    Log.noticeln("SCREEN_3_CS: %d", SCREEN_3_CS);
    Log.noticeln("SCREEN_4_CS: %d", SCREEN_4_CS);
    Log.noticeln("SCREEN_5_CS: %d", SCREEN_5_CS);

    instance = this;
}

void ScreenManager::setFont(TTF_Font font) {
    ScopedScreenFontLock lock;
    m_desiredFont = font;
    if (font == m_curFont) {
        // nothing to do
        return;
    }
    m_render.unloadFont();
    // Font is now unloaded
    m_curFont = TTF_Font::NONE;
    if (font == TTF_Font::NONE) {
        // just unload
        return;
    }
    const uint32_t freeBefore = Utils::getDramFree();
    const uint32_t totalBefore = Utils::getDramTotal();
    auto tryLoad = [&](TTF_Font f) -> FT_Error {
        switch (f) {
        case ROBOTO_REGULAR:
            return m_render.loadFont(robotoRegular_start, robotoRegular_end - robotoRegular_start);
        case FINAL_FRONTIER:
            return m_render.loadFont(finalFrontier_start, finalFrontier_end - finalFrontier_start);
        case DSEG7:
            return m_render.loadFont(dseg7_start, dseg7_end - dseg7_start);
        case DSEG14:
            return m_render.loadFont(dseg14_start, dseg14_end - dseg14_start);
        default:
            return 1;
        }
    };

    // 0 is success; retry briefly if Core 0 is at peak TLS handshake heap usage
    FT_Error error = tryLoad(font);
    if (error != 0) {
        m_render.unloadFont();
        vTaskDelay(pdMS_TO_TICKS(50));
        error = tryLoad(font);
    }
    if (error == 0) {
        m_curFont = font;
    } else {
        m_render.unloadFont();
        const int32_t dFree = static_cast<int32_t>(Utils::getDramFree()) - static_cast<int32_t>(freeBefore);
        const int32_t dTotal = static_cast<int32_t>(Utils::getDramTotal()) - static_cast<int32_t>(totalBefore);
        Log.errorln("Unable to load TTF font %d (err=0x%x, dramFree=%u, dramMax=%u, dFree=%d, dTotal=%d)",
                    font, static_cast<unsigned int>(error), Utils::getDramFree(), Utils::getDramMaxBlock(),
                    static_cast<int>(dFree), static_cast<int>(dTotal));
    }
}

void ScreenManager::releaseFontForTls() {
    ScopedScreenFontLock lock;
    if (m_curFont != TTF_Font::NONE) {
        m_render.unloadFont();
        m_curFont = TTF_Font::NONE;
    }
}

bool ScreenManager::ensureFontLoaded() {
    if (m_curFont != TTF_Font::NONE) {
        return true;
    }
    if (m_desiredFont == TTF_Font::NONE) {
        return false;
    }
    setFont(m_desiredFont);
    return (m_curFont != TTF_Font::NONE);
}

TFT_eSPI &ScreenManager::getDisplay() {
    return m_tft;
}

OpenFontRender &ScreenManager::getRender() {
    return m_render;
}

// Selects a single screen
void ScreenManager::selectScreen(int screen) {
    // Deselect all screens first: writing CS pins in a single pass can briefly
    // leave both the old and new screen selected at the same time, letting SPI
    // data leak to the wrong orb during the transition.
    for (int i = 0; i < NUM_SCREENS; i++) {
        digitalWrite(m_screen_cs[i], HIGH);
    }
    if (screen < 0 || screen >= NUM_SCREENS) {
        Log.warningln("selectScreen: invalid screen index %d", screen);
        return;
    }
    int targetDisplay = m_rotateDisplays ? NUM_SCREENS - screen - 1 : screen;
    digitalWrite(m_screen_cs[targetDisplay], LOW);
}

// Fills all screens with a color
void ScreenManager::fillAllScreens(uint32_t color) {
    selectAllScreens();
    fillScreen(color);
    reset();
}

// Clears all screens by resetting them to black
void ScreenManager::clearAllScreens() {
    fillAllScreens(TFT_BLACK);
}

// Clears one screens by resetting it to black
void ScreenManager::clearScreen(int screen) {
    if (screen >= 0) {
        selectScreen(screen);
    }
    fillScreen(TFT_BLACK);
}

void ScreenManager::fillScreen(uint32_t color) {
    m_tft.fillScreen(dim(color));
    // Set background for aliasing as well
    m_render.setBackgroundColor(dim(color));
}

bool ScreenManager::setBrightness(uint8_t brightness) {
    if (m_brightness != brightness) {
        Log.noticeln("Brightness set to %d", brightness);
        m_brightness = brightness;
        return true;
    } else {
        return false;
    }
}

uint8_t ScreenManager::getBrightness() {
    return m_brightness;
}

void ScreenManager::setFontColor(uint32_t color) {
    m_render.setFontColor(dim(color));
}

void ScreenManager::setFontColor(uint32_t color, uint32_t background) {
    m_render.setFontColor(dim(color));
    m_render.setBackgroundColor(dim(background));
}

void ScreenManager::setBackgroundColor(uint32_t color) {
    m_render.setBackgroundColor(dim(color));
}

void ScreenManager::setAlignment(Align align) {
    m_render.setAlignment(align);
}

void ScreenManager::setFontSize(uint32_t size) {
    m_render.setFontSize(size);
}

// Selects all screens
// I don't think that state should be used, It's kinda weird saying "ow select
// all the screens to "off"
void ScreenManager::selectAllScreens() {
    for (int i = 0; i < NUM_SCREENS; i++) {
        digitalWrite(m_screen_cs[i], LOW);
    }
}

// Unselect all screens
void ScreenManager::reset() {
    for (int i = 0; i < NUM_SCREENS; i++) {
        digitalWrite(m_screen_cs[i], HIGH);
    }
}

unsigned int ScreenManager::calculateFitFontSize(uint32_t limit_width, uint32_t limit_height, Layout layout, const String &text) {
    ScopedScreenFontLock lock;
    if (text.isEmpty() || !ensureFontLoaded()) {
        return 0;
    }
    unsigned int calcFontSize = m_render.calculateFitFontSize(limit_width, limit_height, layout, text.c_str());
    // Log.traceln("calcFitFontSize: t=%s, w=%d, h=%d -> fs=%d", str, limit_width, limit_height, calcFontSize);
    return calcFontSize;
}

void ScreenManager::drawString(const String &text, int x, int y) {
    // Use current font size and alignment
    drawString(text, x, y, 0, m_render.getAlignment());
}

void ScreenManager::drawString(const String &text, int x, int y, unsigned int fontSize, Align align, int32_t fgColor, int32_t bgColor, bool applyScale) {
    ScopedScreenFontLock lock;
    if (!ensureFontLoaded()) {
        Log.warningln("drawString skipped: no TTF font loaded");
        return;
    }

    if (fontSize == 0) {
        // Keep current font size
        fontSize = m_render.getFontSize();
    } else if (applyScale) {
        fontSize = getScaledFontSize(fontSize);
    }
    if (fgColor == -1) {
        // Keep current FG color
        fgColor = m_render.getFontColor();
    } else {
        fgColor = dim(fgColor);
    }
    if (bgColor == -1) {
        // Keep current BG color
        bgColor = m_render.getBackgroundColor();
    } else {
        bgColor = dim(bgColor);
    }

    // Dirty hack to correct misaligned Y
    // See https://github.com/takkaO/OpenFontRender/issues/38
    FT_BBox box = m_render.calculateBoundingBox(0, 0, fontSize, Align::TopLeft, Layout::Horizontal, text.c_str());
    m_render.setAlignment(align);
    m_render.setFontSize(fontSize);
    m_render.drawString(text.c_str(), x, y - box.yMin, fgColor, bgColor);
}

void ScreenManager::drawCentreString(const String &text, int x, int y, unsigned int fontSize) {
    drawString(text, x, y, fontSize, Align::MiddleCenter);
}

void ScreenManager::drawFittedString(const String &text, int x, int y, int limit_w, int limit_h, Align align) {
    ScopedScreenFontLock lock;
    if (text.isEmpty()) {
        return;
    }
    if (!ensureFontLoaded()) {
        Log.warningln("drawFittedString skipped: no TTF font loaded");
        return;
    }
    unsigned int fontSize = calculateFitFontSize(limit_w, limit_h, Layout::Horizontal, text);
    if (fontSize == 0) {
        return;
    }
    drawString(text, x, y, fontSize, align, -1, -1, false);
}

void ScreenManager::drawFittedString(const String &text, int x, int y, int limit_w, int limit_h) {
    drawFittedString(text, x, y, limit_w, limit_h, m_render.getAlignment());
}

void ScreenManager::drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    m_tft.drawRect(x, y, w, h, dim(color));
}

void ScreenManager::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    m_tft.fillRect(x, y, w, h, dim(color));
}

void ScreenManager::drawLine(int32_t xs, int32_t ys, int32_t xe, int32_t ye, uint32_t color) {
    m_tft.drawLine(xs, ys, xe, ye, dim(color));
}

void ScreenManager::drawArc(int32_t x, int32_t y, int32_t r, int32_t ir, uint32_t startAngle, uint32_t endAngle, uint32_t fg_color, uint32_t bg_color, bool smoothArc) {
    m_tft.drawArc(x, y, r, ir, startAngle, endAngle, dim(fg_color), dim(bg_color), smoothArc);
}

void ScreenManager::drawSmoothArc(int32_t x, int32_t y, int32_t r, int32_t ir, uint32_t startAngle, uint32_t endAngle, uint32_t fg_color, uint32_t bg_color, bool roundEnds) {
    m_tft.drawSmoothArc(x, y, r, ir, startAngle, endAngle, dim(fg_color), dim(bg_color), roundEnds);
}

void ScreenManager::drawTriangle(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3, uint32_t color) {
    m_tft.drawTriangle(x1, y1, x2, y2, x3, y3, dim(color));
}

void ScreenManager::fillTriangle(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3, uint32_t color) {
    m_tft.fillTriangle(x1, y1, x2, y2, x3, y3, dim(color));
}

void ScreenManager::drawCircle(int32_t x, int32_t y, int32_t r, uint32_t color) {
    m_tft.drawCircle(x, y, r, dim(color));
}

void ScreenManager::fillCircle(int32_t x, int32_t y, int32_t r, uint32_t color) {
    m_tft.fillCircle(x, y, r, dim(color));
}

unsigned int ScreenManager::getScaledFontSize(unsigned int fontSize) {
    for (TTF_FontMetric metric : ttfFontMetrics) {
        if (metric.font == m_curFont) {
            return round(metric.scale * fontSize);
        }
    }
    return fontSize;
}

// get the dimmed color (using current brightness)
uint16_t ScreenManager::dim(uint16_t color) {
    return Utils::rgb565dim(color, m_brightness);
}

int16_t ScreenManager::getLegacyFontHeight() {
    return m_tft.fontHeight();
}

void ScreenManager::setLegacyTextColor(uint16_t color) {
    m_tft.setTextColor(dim(color));
}

void ScreenManager::setLegacyTextColor(uint16_t fgcolor, uint16_t bgcolor, bool bgfill) {
    m_tft.setTextColor(dim(fgcolor), dim(bgcolor), bgfill);
}

void ScreenManager::setLegacyTextDatum(uint8_t datum) {
    m_tft.setTextDatum(datum);
}

void ScreenManager::setLegacyTextSize(uint8_t size) {
    m_tft.setTextSize(size);
}

void ScreenManager::setLegacyTextFont(uint8_t font) {
    m_tft.setTextFont(font);
}

static constexpr size_t kMaxLegacyStringLen = 128;

void ScreenManager::drawLegacyString(const String &string, int32_t x, int32_t y) {
    if (string.length() > kMaxLegacyStringLen) {
        m_tft.drawString(string.substring(0, kMaxLegacyStringLen), x, y);
        return;
    }
    m_tft.drawString(string, x, y);
}

void ScreenManager::drawLegacyString(const String &string, int32_t x, int32_t y, uint8_t font) {
    if (string.length() > kMaxLegacyStringLen) {
        m_tft.drawString(string.substring(0, kMaxLegacyStringLen), x, y, font);
        return;
    }
    m_tft.drawString(string, x, y, font);
}

int16_t ScreenManager::drawLegacyChar(uint16_t uniCode, int32_t x, int32_t y, uint8_t font) {
    return m_tft.drawChar(uniCode, x, y, font);
}

int16_t ScreenManager::width() {
    return m_tft.width();
}

int16_t ScreenManager::height() {
    return m_tft.height();
}

void ScreenManager::setTextColor(uint16_t c) {
    m_tft.setTextColor(dim(c));
}
void ScreenManager::setTextColor(uint16_t c, uint16_t b) {
    m_tft.setTextColor(dim(c), dim(b));
}
void ScreenManager::setTextColor(uint16_t c, uint16_t b, bool bgfill) {
    m_tft.setTextColor(dim(c), dim(b), bgfill);
}

uint16_t ScreenManager::color565(uint8_t r, uint8_t g, uint8_t b) {
    return m_tft.color565(r, g, b);
}

void ScreenManager::setCursor(int16_t x, int16_t y) {
    m_tft.setCursor(x, y);
}

void ScreenManager::setTextSize(uint8_t s) {
    m_tft.setTextSize(s);
}

void ScreenManager::print(String s) {
    m_tft.print(s);
}
void ScreenManager::print(char c) {
    m_tft.print(c);
}

// Static function to be used in TJpgDec callback
bool ScreenManager::tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap) {
    if (instance == nullptr) {
        Log.warningln("TFT_Output not possible, ScreenManager instance not initialized");
        return false;
    }
    uint8_t brightness = instance->getBrightness();
    uint32_t imageColor = instance->m_imageColor;
    TFT_eSPI &tft = instance->getDisplay();
    if (y >= tft.height() || x >= tft.width())
        return 0;
    if (imageColor != 0) {
        // We have an image color set, let's use it
        Utils::colorizeImageData(bitmap, w * h, imageColor, 1.25, true);
    }
    if (brightness != 255) {
        // Dim bitmap
        Utils::rgb565dimBitmap(bitmap, w * h, brightness, true);
    }
    tft.pushImage(x, y, w, h, bitmap);
    return true;
}

JRESULT ScreenManager::drawJpg(int32_t x, int32_t y, const uint8_t jpeg_data[], uint32_t data_size, uint8_t scale, uint32_t imageColor) {
    // Set scale
    TJpgDec.setJpgScale(scale);
    // Set image color
    m_imageColor = imageColor;
    JRESULT result = TJpgDec.drawJpg(x, y, jpeg_data, data_size);
    // Reset image color
    m_imageColor = 0;
    return result;
}

JRESULT ScreenManager::drawFsJpg(int32_t x, int32_t y, const char *filename, uint8_t scale, uint32_t imageColor) {
    // Set scale
    TJpgDec.setJpgScale(scale);
    // Set image color
    m_imageColor = imageColor;
    JRESULT result = TJpgDec.drawFsJpg(x, y, filename, LittleFS);
    // Reset image color
    m_imageColor = 0;
    return result;
}