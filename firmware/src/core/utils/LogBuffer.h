#ifndef LOG_BUFFER_H
#define LOG_BUFFER_H

#include "GlobalTime.h"
#include "config_helper.h"
#include <Arduino.h>
#include <TimeLib.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>

// Tees ArduinoLog output to both Serial and an in-RAM ring buffer for /logs
class LogBuffer : public Print {
public:
    static constexpr size_t BUFFER_SIZE = 6144;

    static LogBuffer &getInstance() {
        static LogBuffer instance;
        return instance;
    }

    size_t write(uint8_t c) override {
        Serial.write(c);
        char ts[20];
        size_t tsLen = 0;
#ifndef LOG_TIMESTAMP
        if (m_atLineStart && c != '\r' && c != '\n') {
            tsLen = formatTimestamp(ts, sizeof(ts));
        }
#endif
        portENTER_CRITICAL(&m_mux);
#ifndef LOG_TIMESTAMP
        if (m_atLineStart && c != '\r' && c != '\n' && tsLen > 0) {
            pushRaw(ts, tsLen);
            m_atLineStart = false;
        }
#endif
        pushByte(static_cast<char>(c));
        if (c == '\n') {
            m_atLineStart = true;
        }
        portEXIT_CRITICAL(&m_mux);
        return 1;
    }

    size_t write(const uint8_t *buffer, size_t size) override {
        if (!buffer || size == 0) {
            return 0;
        }
        Serial.write(buffer, size);
        char ts[20];
        size_t tsLen = 0;
#ifndef LOG_TIMESTAMP
        tsLen = formatTimestamp(ts, sizeof(ts));
#endif
        portENTER_CRITICAL(&m_mux);
        for (size_t i = 0; i < size; i++) {
            char ch = static_cast<char>(buffer[i]);
#ifndef LOG_TIMESTAMP
            if (m_atLineStart && ch != '\r' && ch != '\n' && tsLen > 0) {
                pushRaw(ts, tsLen);
                m_atLineStart = false;
            }
#endif
            pushByte(ch);
            if (ch == '\n') {
                m_atLineStart = true;
            }
        }
        portEXIT_CRITICAL(&m_mux);
        return size;
    }

    String getText() {
        char *snapshot = static_cast<char *>(malloc(BUFFER_SIZE + 1));
        if (!snapshot) {
            return String();
        }
        size_t len = 0;
        bool wrapped = false;
        portENTER_CRITICAL(&m_mux);
        len = m_count;
        wrapped = (m_count == BUFFER_SIZE);
        if (len > 0) {
            size_t start = wrapped ? m_head : 0;
            size_t firstPart = (BUFFER_SIZE - start < len) ? (BUFFER_SIZE - start) : len;
            memcpy(snapshot, m_buf + start, firstPart);
            if (len > firstPart) {
                memcpy(snapshot + firstPart, m_buf, len - firstPart);
            }
        }
        portEXIT_CRITICAL(&m_mux);
        snapshot[len] = '\0';

        size_t offset = 0;
        if (wrapped) {
            while (offset < len && snapshot[offset] != '\n') {
                offset++;
            }
            if (offset < len && snapshot[offset] == '\n') {
                offset++;
            }
        }
        String out(snapshot + offset);
        free(snapshot);
        return out;
    }

    void clear() {
        portENTER_CRITICAL(&m_mux);
        m_head = 0;
        m_count = 0;
        m_atLineStart = true;
        portEXIT_CRITICAL(&m_mux);
    }

private:
    LogBuffer() = default;

    inline void pushByte(char ch) {
        m_buf[m_head] = ch;
        m_head = (m_head + 1) % BUFFER_SIZE;
        if (m_count < BUFFER_SIZE) {
            m_count++;
        }
    }

    inline void pushRaw(const char *data, size_t len) {
        for (size_t i = 0; i < len; i++) {
            pushByte(data[i]);
        }
    }

    static size_t formatTimestamp(char *out, size_t outSize) {
        time_t now_s = GlobalTime::getUnixEpochIfAvailable();
        if (now_s > 0) {
            // Pure integer math avoids TimeLib's non-thread-safe global tm cache across Core 0/1
            unsigned long secOfDay = static_cast<unsigned long>(now_s) % 86400UL;
            unsigned int hh = static_cast<unsigned int>(secOfDay / 3600UL);
            unsigned int mm = static_cast<unsigned int>((secOfDay % 3600UL) / 60UL);
            unsigned int ss = static_cast<unsigned int>(secOfDay % 60UL);
            int n = snprintf(out, outSize, "%02u:%02u:%02u ", hh, mm, ss);
            return (n > 0) ? static_cast<size_t>(n) : 0;
        }
        unsigned long now_ms = millis();
        unsigned long secOfDay = (now_ms / 1000UL) % 86400UL;
        unsigned int hh = static_cast<unsigned int>(secOfDay / 3600UL);
        unsigned int mm = static_cast<unsigned int>((secOfDay % 3600UL) / 60UL);
        unsigned int ss = static_cast<unsigned int>(secOfDay % 60UL);
        int n = snprintf(out, outSize, "%02u:%02u:%02u.%03lu ", hh, mm, ss, now_ms % 1000UL);
        return (n > 0) ? static_cast<size_t>(n) : 0;
    }

    char m_buf[BUFFER_SIZE] = {};
    size_t m_head = 0;
    size_t m_count = 0;
    bool m_atLineStart = true;
    portMUX_TYPE m_mux = portMUX_INITIALIZER_UNLOCKED;
};

#endif // LOG_BUFFER_H
