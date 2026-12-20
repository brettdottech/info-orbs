/*
  DigitalRainAnimation.hpp - Library for Digital Rain Animation(MATRIX EFFECT).
  Created by Eric Nam, November 08, 2021.
  Released into the public domain.
*/
#ifndef DIGITAL_RAIN_ANIMATION_H
#define DIGITAL_RAIN_ANIMATION_H

#define FONT_SIZE 2 // set font size 2
#define LINE_WIDTH 12 // width for font size 2
#define LETTER_HEIGHT 14 // height for font size 2
#define KEY_RESET_TIME 60 * 1000 // 60 seconds reset time
#include "Widget.h"
#include "config_helper.h"
#include <string>
#include <vector>

enum AnimMode { SHOWCASE,
                MATRIX,
                TEXT1 };

class DigitalRainAnimation {
public:
    //    DigitalRainAnimation();

    // initialization
    void init(ScreenManager *gfx, bool biggerText = false, bool alphabetOnly = false) {
        _gfx = gfx;
        _animMode = MATRIX;
        line_len_min = 3;
        line_len_max = 20;
        line_speed_min = 3;
        line_speed_max = 15;
        timeFrame = 100;
        isAlphabetOnly = alphabetOnly;
        setBigText(biggerText);
        prepareAnim();
    }

    // setup for Matrix
    void setup(int new_line_len_min, int new_line_len_max, int new_line_speed_min, int new_line_speed_max, int matrix_timeFrame) {
        line_len_min = (new_line_len_min > 0) ? new_line_len_min : 1;
        line_len_max = (new_line_len_max >= line_len_min) ? new_line_len_max : line_len_min;
        line_speed_min = (new_line_speed_min > 0) ? new_line_speed_min : 1;
        line_speed_max = (new_line_speed_max >= line_speed_min) ? new_line_speed_max : line_speed_min;
        matrixTimeFrame = (matrix_timeFrame >= 0) ? matrix_timeFrame : 0;
        timeFrame = matrixTimeFrame;
        prepareAnim();
    }

    // setup for Text Animation
    void setTextAnimMode(AnimMode animMode, std::string msg, int startX = 60, int startY = 60, int text_timeFrame = 400) {
        _animMode = animMode;
        setAnimText(msg);
        textStartX = startX;
        textStartY = startY;
        textTimeFrame = text_timeFrame;
        timeFrame = textTimeFrame;
    }

    // set Animation Text
    void setAnimText(std::string msg) {
        textMessage = msg;
        workingTextMessage = textMessage;
        timeFrame = 400;
    }

    // set Head Char Color
    void setHeadCharColor(uint8_t red, uint8_t green, uint8_t blue) {
        if (!_gfx)
            return;
        headCharColor = _gfx->color565(red, green, blue);
    }

    // set Text Color
    void setTextColor(uint8_t red, uint8_t green, uint8_t blue) {
        if (!_gfx)
            return;
        textColor = _gfx->color565(red, green, blue);
    }

    // set BG Color
    void setBGColor(uint8_t red, uint8_t green, uint8_t blue) {
        if (!_gfx)
            return;
        bgColor = _gfx->color565(red, green, blue);
    }

    // updating screen
    void loop() {
        if (_gfx == NULL)
            return;

        uint32_t currentTime = millis();
        if (((currentTime - lastUpdatedKeyTime) > KEY_RESET_TIME)) {
            resetKey();
        }

        if ((currentTime - lastDrawTime) < static_cast<uint32_t>(timeFrame > 0 ? timeFrame : 0)) {
            return;
        }

        if (isPlaying) {
            switch (_animMode) {
            case MATRIX:
                for (int i = 0; i < numOfline; i++)
                    lineAnimation(i);
                break;
            case SHOWCASE:
            case TEXT1:
                textAnimation();
                break;
            }
        }

        lastDrawTime = currentTime;
    }

    // a function to stop animation.
    void pause() {
        isPlaying = false;
    }

    // a function to resume animation.
    void resume() {
        isPlaying = true;
    }

private:
    ScreenManager *_gfx = nullptr;
    AnimMode _animMode = MATRIX;
    int line_len_min = 3; // minimum length of characters
    int line_len_max = 20; // maximum length of characters
    int line_speed_min = 3; // minimum vertical move speed
    int line_speed_max = 15; // maximum vertical move speed
    int width = 0, height = 0; // width, height of display
    int numOfline = 0; // number of calculated row
    int timeFrame = 100; // time frame for drawing
    int matrixTimeFrame = 100; // time frame for drawing
    uint8_t fontSize = FONT_SIZE; // default font size 2
    uint8_t lineWidth = LINE_WIDTH; // default line width
    uint8_t letterHeight = LETTER_HEIGHT; // default letter height
    bool isPlaying = false; // boolean for play or pause
    bool isAlphabetOnly = false; // boolean for showing Alphabet only
    uint32_t lastDrawTime = 0; // checking last drawing time
    uint32_t lastUpdatedKeyTime = 0; // checking last generating key time
    uint16_t headCharColor = 0; // having a text color
    uint16_t textColor = 0; // having a text color
    uint16_t bgColor = 0; // having a bg color
    std::vector<int> line_length; // dynamic array for each line of vertical length
    std::vector<int> line_pos; // dynamic array for each line Y position
    std::vector<int> line_speed; // dynamic array for each line speed
    std::string keyString; // storing generated key

    uint8_t textStartX = 0; // cursor X for text
    uint8_t textStartY = 0; // cursor Y for text
    int textTimeFrame = 400; // text time frame for drawing
    std::string textMessage; // storing text message
    std::string workingTextMessage; // working text message

    void prepareAnim() {
        if (_gfx == NULL || lineWidth == 0)
            return;

        setHeadCharColor(255, 255, 255);
        setTextColor(0, 255, 0);
        setBGColor(0, 0, 0);

        lastDrawTime = millis() - timeFrame;
        width = _gfx->width();
        height = _gfx->height();
        _gfx->fillRect(0, 0, width, height, bgColor);
        _gfx->setTextColor(textColor, bgColor);
        numOfline = width / lineWidth + 1;

        line_length.clear();
        line_pos.clear();
        line_speed.clear();
        line_length.reserve(numOfline);
        line_pos.reserve(numOfline);
        line_speed.reserve(numOfline);

        for (int i = 0; i < numOfline; i++) {
            int len = getRandomNum(line_len_min, line_len_max);
            line_length.push_back(len);
            line_pos.push_back(setYPos(len) - letterHeight);
            line_speed.push_back(getRandomNum(line_speed_min, line_speed_max));
        }

        isPlaying = true;
        lastUpdatedKeyTime = millis() - timeFrame;
    }

    // updating each line with a new length, Y position, and speed.
    void lineUpdate(int lineNum) {
        line_length[lineNum] = getRandomNum(line_len_min, line_len_max);
        line_pos[lineNum] = setYPos(line_length[lineNum]);
        line_speed[lineNum] = getRandomNum(line_speed_min, line_speed_max);
    }

    // while moving vertically, the color value changes and the character changes as well.
    // if a random key is generated, switch to red.
    void lineAnimation(int lineNum) {
        int startX = lineNum * lineWidth;
        int currentY = -letterHeight;
        bool isKeyMode = keyString.length() > 0;
        int colTop = line_pos[lineNum] - letterHeight;
        int colBot = line_pos[lineNum] + line_length[lineNum] * letterHeight + letterHeight;
        if (colBot < 0 || colTop >= height) {
            // Entire column is off-screen: just advance position without SPI traffic
            line_pos[lineNum] += line_speed[lineNum];
            if (line_pos[lineNum] >= height) {
                lineUpdate(lineNum);
            }
            return;
        }
        int clearTop = (colTop - line_speed[lineNum] - letterHeight) > 0 ? (colTop - line_speed[lineNum] - letterHeight) : 0;
        int clearBot = (colBot < height) ? colBot : height;
        if (clearBot > clearTop) {
            _gfx->fillRect(startX, clearTop, lineWidth, clearBot - clearTop, bgColor);
        }

        _gfx->setTextSize(fontSize);
        for (int i = 0; i < line_length[lineNum]; i++) {
            int drawY = line_pos[lineNum] + currentY;
            if (drawY >= -letterHeight && drawY < height) {
                int colorVal = map(i, 0, line_length[lineNum], 10, 255);
                uint16_t lumColor = luminance(textColor, colorVal);
                _gfx->setTextColor(isKeyMode ? _gfx->color565(colorVal, 0, 0) : lumColor, bgColor);
                _gfx->setCursor(startX, drawY);
                _gfx->print(isAlphabetOnly ? getAbcASCIIChar() : getASCIIChar());
            }
            currentY = (i * letterHeight);
        }

        int headY = line_pos[lineNum] + currentY;
        if (headY >= -letterHeight && headY < height) {
            _gfx->setTextColor(headCharColor, bgColor);
            _gfx->setCursor(startX, headY);
            if (keyString.length() > static_cast<size_t>(lineNum)) {
                _gfx->print(keyString.at(lineNum));
            } else {
                _gfx->print(isAlphabetOnly ? getAbcASCIIChar() : getASCIIChar());
            }
        }

        line_pos[lineNum] += line_speed[lineNum];

        if (line_pos[lineNum] >= height) {
            lineUpdate(lineNum);
        }
    }

    // a function that gets randomly from ASCII codes 33 to 65 and 91 to 126. (Zero heap allocs!)
    char getASCIIChar() {
        return static_cast<char>(random(0, 2) == 0 ? random(33, 65) : random(91, 126));
    }

    // a function that gets only alphabets from ASCII code. (Zero heap allocs!)
    char getAbcASCIIChar() {
        return static_cast<char>(random(0, 2) == 0 ? random(65, 91) : random(97, 123));
    }

    // move the position to start from out of the screen.
    int setYPos(int lineLen) {
        return lineLen * -20;
    }

    // the function is to get the random number (including max)
    int getRandomNum(int min, int max) {
        return random(min, max + 1);
    }

    // the function is to generate a random key with length with a length
    std::string getKey(int key_length) {
        resetKey();
        int maxKeyLength = (key_length > 0 ? (key_length > numOfline ? numOfline : key_length) : numOfline);

        for (int i = 0; i < maxKeyLength; i++) {
            keyString.push_back(getAbcASCIIChar());
        }

        return keyString;
    }

    // the function is to remove the generated key
    void resetKey() {
        keyString = "";
        lastUpdatedKeyTime = millis();
    }

    // set Text Bigger
    void setBigText(bool isOn) {
        fontSize = isOn ? FONT_SIZE * 2 : FONT_SIZE;
        lineWidth = isOn ? LINE_WIDTH * 2 : LINE_WIDTH;
        letterHeight = isOn ? LETTER_HEIGHT * 1.6 : LETTER_HEIGHT;
    }

    // From TFT_eFEX
    // https://github.com/Bodmer/TFT_eFEX
    uint16_t luminance(uint16_t color, uint8_t luminance) {
        // Extract rgb colours and stretch range to 0 - 255
        uint16_t r = (color & 0xF800) >> 8;
        r |= (r >> 5);
        uint16_t g = (color & 0x07E0) >> 3;
        g |= (g >> 6);
        uint16_t b = (color & 0x001F) << 3;
        b |= (b >> 5);

        b = ((b * (uint16_t) luminance + 255) >> 8) & 0x00F8;
        g = ((g * (uint16_t) luminance + 255) >> 8) & 0x00FC;
        r = ((r * (uint16_t) luminance + 255) >> 8) & 0x00F8;

        return (r << 8) | (g << 3) | (b >> 3);
    }

    // the function is to run text animation
    void textAnimation() {
        int textMsgLength = workingTextMessage.length();

        if (textMsgLength <= 0) {
            _gfx->fillRect(0, 0, _gfx->width(), _gfx->height(), bgColor);
            if (_animMode == TEXT1) {
                _gfx->setTextSize(fontSize);
                _gfx->setCursor(textStartX, textStartY);
                workingTextMessage = textMessage;
            } else {
                _animMode = MATRIX;
                timeFrame = matrixTimeFrame;
            }
            return;
        }

        char letter = workingTextMessage.at(0);
        if (letter == '\n') {
            _gfx->fillRect(0, 0, _gfx->width(), _gfx->height(), bgColor);
            _gfx->setTextSize(fontSize);
            _gfx->setCursor(textStartX, textStartY);
        } else {
            _gfx->print(letter);
        }

        workingTextMessage.erase(0, 1);
    }
};

#endif