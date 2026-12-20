#include "WebDataElementImageModel.h"

int32_t WebDataElementImageModel::getX() {
    return m_x;
}

void WebDataElementImageModel::setX(int32_t x) {
    if (m_x != x) {
        m_x = x;
        m_changed = true;
    }
}

int32_t WebDataElementImageModel::getY() {
    return m_y;
}

void WebDataElementImageModel::setY(int32_t y) {
    if (m_y != y) {
        m_y = y;
        m_changed = true;
    }
}

String WebDataElementImageModel::getImage() {
    return m_image;
}

void WebDataElementImageModel::setImage(String image) {
    if (m_image != image) {
        m_image = image;
        m_changed = true;
    }
}

void WebDataElementImageModel::parseData(const JsonObject &doc, int32_t defaultColor, int32_t defaultBackground) {
    if (doc["x"].is<int32_t>()) {
        setX(doc["x"].as<int32_t>());
    }
    if (doc["y"].is<int32_t>()) {
        setY(doc["y"].as<int32_t>());
    }
    if (const char *image = doc["image"]) {
        setImage(image);
    }
    // if (const char* imageUrl = doc["imageUrl"]) {
    //     setImageUrl(imageUrl);
    // }
    // if (const char* imageBytes = doc["imageBytes"]) {
    //     setImageBytes(imageBytes);
    // }
}

void WebDataElementImageModel::draw(ScreenManager &manager) {
    // TODO implement displaying an image
    //  display.drawImage(getImage(), getX(), getY());
}
