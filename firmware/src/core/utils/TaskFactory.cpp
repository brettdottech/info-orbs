#include "TaskFactory.h"
#include "GlobalResources.h"
#include "MainHelper.h"
#include "ScreenManager.h"
#include "TaskManager.h"
#include "Utils.h"
#include <ArduinoLog.h>
#include <HTTPClient.h>
#include <WiFi.h>

namespace {
    class ScopedDrawTlsLock {
    public:
        explicit ScopedDrawTlsLock(bool enabled) : m_enabled(enabled) {
            lock();
        }
        void lock() {
            if (m_enabled && !m_locked && drawTlsMutex != nullptr) {
                // Wait for any in-progress Core 1 drawCurrent() (<= 500 ms) to finish before mbedTLS allocates ~50 KB
                m_locked = (xSemaphoreTakeRecursive(drawTlsMutex, pdMS_TO_TICKS(1500)) == pdTRUE);
                if (m_locked) {
                    if (ScreenManager *sm = ScreenManager::getInstance()) {
                        sm->releaseFontForTls();
                    }
                }
            }
        }
        bool isLocked() const {
            return m_locked;
        }
        void unlock() {
            if (m_locked && drawTlsMutex != nullptr) {
                xSemaphoreGiveRecursive(drawTlsMutex);
                m_locked = false;
            }
        }
        ~ScopedDrawTlsLock() {
            unlock();
        }

    private:
        bool m_enabled = false;
        bool m_locked = false;
    };
} // namespace

String HttpSession::extractOrigin(const String &url) {
    int schemeEnd = url.indexOf("://");
    if (schemeEnd < 0) {
        return "";
    }
    int pathStart = url.indexOf('/', schemeEnd + 3);
    String origin = (pathStart >= 0) ? url.substring(0, pathStart) : url;
    origin.toLowerCase();
    return origin;
}

void HttpSession::close() {
    if (m_http) {
        m_http->setReuse(false);
        m_http->end();
        m_http.reset(); // Destroy HTTPClient before freeing m_client so _client can never dangle
    }
    if (m_client != nullptr) {
        m_client->stop();
        delete m_client;
        m_client = nullptr;
    }
    m_origin = "";
    m_reuseCount = 0;
}

bool HttpSession::waitForTlsHeap() {
    // mbedTLS needs ~18 KB contiguous + ~48 KB total free 8-bit DRAM for a clean handshake.
    // Yield briefly if Core 1 (OpenFontRender/WebServer) holds a transient allocation.
    constexpr size_t MIN_TLS_MAX_BLK = 18432;
    constexpr size_t MIN_TLS_FREE = 48000;
    const unsigned long start = millis();
    while ((Utils::getDramMaxBlock() < MIN_TLS_MAX_BLK || Utils::getDramFree() < MIN_TLS_FREE) &&
           (millis() - start) < 2000UL) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    const size_t freeHeap = Utils::getDramFree();
    const size_t maxBlk = Utils::getDramMaxBlock();
    if (maxBlk < MIN_TLS_MAX_BLK || freeHeap < MIN_TLS_FREE) {
        Log.warningln("HTTPS skipped (low DRAM after wait: free=%u, maxBlk=%u)",
                      static_cast<unsigned int>(freeHeap), static_cast<unsigned int>(maxBlk));
        return false;
    }
    return true;
}

bool HttpSession::isTruncatedJson(const String &body) {
    int start = 0;
    int end = static_cast<int>(body.length()) - 1;
    while (start <= end && (body[start] == ' ' || body[start] == '\r' || body[start] == '\n' || body[start] == '\t')) {
        start++;
    }
    while (end >= start && (body[end] == ' ' || body[end] == '\r' || body[end] == '\n' || body[end] == '\t')) {
        end--;
    }
    if (start > end) {
        return true;
    }
    const char first = body[start];
    const char last = body[end];
    if (first == '{' && last != '}') {
        return true;
    }
    if (first == '[' && last != ']') {
        return true;
    }
    return false;
}

bool HttpSession::openClientForOrigin(const String &origin, bool isHttps) {
    close();
    if (isHttps) {
        if (!waitForTlsHeap()) {
            return false;
        }
        auto *secureClient = new (std::nothrow) WiFiClientSecure();
        if (secureClient == nullptr) {
            return false;
        }
        secureClient->setInsecure(); // Bypass SSL certificate validation
        secureClient->setHandshakeTimeout(12); // 12s TLS handshake timeout for weak WiFi
        secureClient->setTimeout(10); // 10s socket read timeout
        m_client = secureClient;
    } else {
        m_client = new (std::nothrow) WiFiClient();
        if (m_client == nullptr) {
            return false;
        }
        m_client->setTimeout(8);
    }
    m_http.reset(new (std::nothrow) HTTPClient());
    if (!m_http) {
        delete m_client;
        m_client = nullptr;
        return false;
    }
    m_origin = origin;
    m_reuseCount = 0;
    return true;
}

int HttpSession::get(const String &url, String &response, bool keepAliveHint) {
    const bool isHttps = url.startsWith("https://");
    const String origin = extractOrigin(url);
    if (origin.isEmpty()) {
        Log.errorln("HTTP invalid URL: %s", url.c_str());
        return HTTPC_ERROR_CONNECTION_REFUSED;
    }

    if (WiFi.status() != WL_CONNECTED) {
        Log.warningln("HTTP skipped: WiFi not connected (status=%d) for %s", static_cast<int>(WiFi.status()), origin.c_str());
        close();
        return HTTPC_ERROR_NOT_CONNECTED;
    }

    // Disable TLS keep-alive reuse for HTTPS to prevent stale-socket mbedTLS panics and free ~42 KB immediately after each request.
    const bool effectiveKeepAlive = (!isHttps && keepAliveHint);

    MainHelper::setCrashBreadcrumb("HTTP:WAIT", 0);
    ScopedDrawTlsLock tlsLock(isHttps);
    if (isHttps && drawTlsMutex != nullptr && !tlsLock.isLocked()) {
        Log.warningln("HTTPS skipped (draw lock busy) for %s", origin.c_str());
        return HTTPC_ERROR_CONNECTION_REFUSED;
    }
    MainHelper::setCrashBreadcrumb("HTTP:GET", 0);

    if (m_client == nullptr || !m_http || origin != m_origin || isHttps) {
        if (!openClientForOrigin(origin, isHttps)) {
            return HTTPC_ERROR_CONNECTION_REFUSED;
        }
    }

    constexpr int MAX_ATTEMPTS = 3;
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
        const bool wasReused = (effectiveKeepAlive && m_reuseCount > 0 && m_client->connected());

        if (!m_http->begin(*m_client, url)) {
            Log.errorln("HTTP begin failed for: %s", url.c_str());
            close();
            return HTTPC_ERROR_CONNECTION_REFUSED;
        }
        m_http->useHTTP10(false);
        m_http->setReuse(effectiveKeepAlive);
        m_http->setConnectTimeout(8000); // 8-second TCP connect timeout for weak WiFi
        m_http->setTimeout(10000); // 10-second read timeout for chunked/slow responses

        const unsigned long reqStart = millis();
        int httpCode = m_http->GET();
        Log.infoln("HTTP GET %s -> code=%d (%l ms, reused=%d, dram=%u, maxBlk=%u)",
                   m_origin.c_str(), httpCode, millis() - reqStart, wasReused ? 1 : 0,
                   Utils::getDramFree(), Utils::getDramMaxBlock());

        const bool transientHttpErr = (httpCode < 0 || httpCode == 502 || httpCode == 503 || httpCode == 504);
        if (transientHttpErr && attempt + 1 < MAX_ATTEMPTS) {
            if (WiFi.status() != WL_CONNECTED) {
                Log.warningln("HTTP aborted: WiFi disconnected (status=%d) for %s", static_cast<int>(WiFi.status()), m_origin.c_str());
                close();
                return HTTPC_ERROR_NOT_CONNECTED;
            }
            if (wasReused) {
                Log.infoln("Keep-alive socket closed for %s (err=%d), retrying fresh connection", m_origin.c_str(), httpCode);
                close();
            } else {
                const uint32_t settleMs = (attempt == 0) ? 500U : 1200U;
                Log.infoln("HTTP request failed for %s (err=%d, rssi=%d), retrying (%d/%d) after %u ms",
                           m_origin.c_str(), httpCode, WiFi.RSSI(), attempt + 2, MAX_ATTEMPTS,
                           static_cast<unsigned int>(settleMs));
                close();
                tlsLock.unlock();
                vTaskDelay(pdMS_TO_TICKS(settleMs));
                tlsLock.lock();
                if (isHttps && drawTlsMutex != nullptr && !tlsLock.isLocked()) {
                    Log.warningln("HTTPS skipped (draw lock busy) for %s", origin.c_str());
                    return HTTPC_ERROR_CONNECTION_REFUSED;
                }
            }
            if (!openClientForOrigin(origin, isHttps)) {
                return HTTPC_ERROR_CONNECTION_REFUSED;
            }
            continue;
        }

        bool forceClose = false;
        if (httpCode > 0) {
            const int expectedLen = m_http->getSize();
            const unsigned long bodyStart = millis();
            response = m_http->getString();
            const unsigned long bodyMs = millis() - bodyStart;
            const bool truncatedLen = (expectedLen > 0 && static_cast<int>(response.length()) < expectedLen);
            const bool truncatedChunked = (expectedLen < 0 && !response.isEmpty() && isTruncatedJson(response));
            const bool truncated = truncatedLen || truncatedChunked;
            if (bodyMs >= 10000UL || !m_client->connected()) {
                forceClose = true;
            }
            if (response.isEmpty() || truncated) {
                Log.warningln("HTTP incomplete body for %s (got=%u, expected=%d, chunkedCut=%d, %l ms, rssi=%d)",
                              m_origin.c_str(), static_cast<unsigned int>(response.length()), expectedLen,
                              truncatedChunked ? 1 : 0, bodyMs, WiFi.RSSI());
                response = "";
                close();
                if (attempt + 1 < MAX_ATTEMPTS && WiFi.status() == WL_CONNECTED) {
                    const uint32_t settleMs = wasReused ? 200U : ((attempt == 0) ? 500U : 1200U);
                    tlsLock.unlock();
                    vTaskDelay(pdMS_TO_TICKS(settleMs));
                    tlsLock.lock();
                    if (isHttps && drawTlsMutex != nullptr && !tlsLock.isLocked()) {
                        Log.warningln("HTTPS skipped (draw lock busy) for %s", origin.c_str());
                        return HTTPC_ERROR_CONNECTION_REFUSED;
                    }
                    if (!openClientForOrigin(origin, isHttps)) {
                        return HTTPC_ERROR_CONNECTION_REFUSED;
                    }
                    continue;
                }
                return HTTPC_ERROR_CONNECTION_LOST;
            }
            m_reuseCount++;
            Log.infoln("HTTP body=%u bytes (%l ms total)", static_cast<unsigned int>(response.length()), millis() - reqStart);
        } else {
            Log.errorln("HTTP request failed, error code: %d (wifi=%d, rssi=%d)", httpCode, static_cast<int>(WiFi.status()), WiFi.RSSI());
        }

        m_http->end();
        if (httpCode < 0 || !effectiveKeepAlive || forceClose) {
            close();
        }
        return httpCode;
    }

    return HTTPC_ERROR_CONNECTION_REFUSED;
}

void TaskFactory::httpGetTask(HttpSession *session, const String &url, Task::ResponseCallback callback, Task::PreProcessCallback preProcess) {
    Log.noticeln("Starting HTTP request for: %s", url.c_str());
    MainHelper::setCrashBreadcrumb("HTTP:WAIT", 0);

    // Only keep the ~40 KB TLS socket open after this request if the next queued task targets the same origin.
    // Closing early frees the TLS buffer BEFORE preProcess() allocates JsonDocuments, preventing heap fragmentation.
    bool keepAliveHint = false;
    if (session != nullptr) {
        String nextUrl;
        if (TaskManager::peekNextUrl(nextUrl)) {
            keepAliveHint = (HttpSession::extractOrigin(nextUrl) == HttpSession::extractOrigin(url));
        }
    }

    String response;
    int httpCode = HTTPC_ERROR_CONNECTION_REFUSED;
    if (session != nullptr) {
        httpCode = session->get(url, response, keepAliveHint);
    } else {
        HttpSession localSession;
        httpCode = localSession.get(url, response, false);
    }

    if (preProcess) {
        MainHelper::setCrashBreadcrumb("HTTP:PRE", 0);
        preProcess(httpCode, response);
    }
    MainHelper::setCrashBreadcrumb("IDLE", 0);

    if (TaskManager::responseQueue != nullptr) {
        auto *responseData = new (std::nothrow) TaskManager::ResponseData{httpCode, response, callback};
        if (!responseData || xQueueSend(TaskManager::responseQueue, &responseData, 0) != pdPASS) {
            Log.errorln("Failed to queue response");
            delete responseData; // Ensure cleanup if queueing fails
        }
    }

#ifdef TASKMANAGER_DEBUG
    Log.noticeln("Active requests now: %u", TaskManager::activeRequests.load());
    UBaseType_t highWater = uxTaskGetStackHighWaterMark(NULL);
    Log.noticeln("Remaining task stack space: %u", static_cast<unsigned int>(highWater));
#endif
}

int HttpSession::getBinary(
    const String &url,
    const String &authHeader,
    size_t maxBytes,
    const std::function<bool()> &isCanceled,
    std::vector<uint8_t> &outData) {
    constexpr size_t MIN_HEAP_HEADROOM = 24576;
    const bool isHttps = url.startsWith("https://");
    const String origin = extractOrigin(url);
    if (origin.isEmpty()) {
        Log.errorln("HTTP invalid binary URL: %s", url.c_str());
        return HTTPC_ERROR_CONNECTION_REFUSED;
    }

    // Keep-alive reuse only for plain HTTP LAN (e.g. Home Assistant camera_proxy); always fresh socket for HTTPS
    const bool allowReuse = !isHttps;
    ScopedDrawTlsLock tlsLock(isHttps);
    if (isHttps && drawTlsMutex != nullptr && !tlsLock.isLocked()) {
        Log.warningln("HTTPS binary skipped (draw lock busy) for %s", origin.c_str());
        return HTTPC_ERROR_CONNECTION_REFUSED;
    }
    if (m_client == nullptr || !m_http || origin != m_origin || isHttps) {
        if (!openClientForOrigin(origin, isHttps)) {
            return HTTPC_ERROR_CONNECTION_REFUSED;
        }
    }

    for (int attempt = 0; attempt < 2; attempt++) {
        const bool wasReused = (allowReuse && m_reuseCount > 0 && m_client->connected());

        if (!m_http->begin(*m_client, url)) {
            Log.errorln("HTTP begin failed for: %s", url.c_str());
            close();
            return HTTPC_ERROR_CONNECTION_REFUSED;
        }
        m_http->useHTTP10(false);
        m_http->setReuse(allowReuse);
        m_http->setConnectTimeout(8000);
        m_http->setTimeout(10000);
        m_http->setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        if (!authHeader.isEmpty()) {
            m_http->addHeader("Authorization", authHeader);
        }

        const unsigned long reqStart = millis();
        int httpCode = m_http->GET();

        if (httpCode < 0 && attempt == 0) {
            if (WiFi.status() != WL_CONNECTED) {
                close();
                return HTTPC_ERROR_NOT_CONNECTED;
            }
            if (wasReused) {
                Log.infoln("Keep-alive socket closed for binary %s (err=%d), retrying fresh connection", m_origin.c_str(), httpCode);
            } else {
                Log.infoln("HTTP binary connect failed for %s (err=%d, rssi=%d), retrying after settle", m_origin.c_str(), httpCode, WiFi.RSSI());
                close();
                tlsLock.unlock();
                vTaskDelay(pdMS_TO_TICKS(300));
                tlsLock.lock();
                if (isHttps && drawTlsMutex != nullptr && !tlsLock.isLocked()) {
                    Log.warningln("HTTPS binary skipped (draw lock busy) for %s", origin.c_str());
                    return HTTPC_ERROR_CONNECTION_REFUSED;
                }
            }
            if (!openClientForOrigin(origin, isHttps)) {
                return HTTPC_ERROR_CONNECTION_REFUSED;
            }
            continue;
        }

        bool keepOpen = false;
        if (isCanceled && isCanceled()) {
            httpCode = -105;
        } else if (httpCode == HTTP_CODE_OK) {
            int contentLen = m_http->getSize();
            size_t freeHeap = Utils::getDramFree();
            size_t maxAlloc = Utils::getDramMaxBlock();
            if (contentLen > 0 && static_cast<size_t>(contentLen) > maxBytes) {
                Log.warningln("HTTP binary fetch exceeds maxBytes (%d > %u)", contentLen, static_cast<unsigned int>(maxBytes));
                httpCode = -100;
            } else if (contentLen > 0 && (static_cast<size_t>(contentLen) + MIN_HEAP_HEADROOM > freeHeap ||
                                          static_cast<size_t>(contentLen) + 12288 > maxAlloc)) {
                Log.warningln("HTTP binary fetch skipped (low heap: need %d, free %u, maxBlock %u)",
                              contentLen, static_cast<unsigned int>(freeHeap), static_cast<unsigned int>(maxAlloc));
                httpCode = -101;
            } else if (contentLen <= 0 && (freeHeap < MIN_HEAP_HEADROOM + 8192 || maxAlloc < 16384)) {
                Log.warningln("HTTP binary fetch skipped (low heap: free %u, maxBlock %u)",
                              static_cast<unsigned int>(freeHeap), static_cast<unsigned int>(maxAlloc));
                httpCode = -101;
            } else {
                outData.clear();
                bool allocOk = true;
                try {
                    if (contentLen > 0) {
                        outData.reserve(static_cast<size_t>(contentLen));
                    } else {
                        outData.reserve(min<size_t>(8192, maxBytes));
                    }
                } catch (const std::bad_alloc &) {
                    Log.warningln("HTTP binary fetch skipped (OOM reserving %d bytes)", contentLen);
                    outData.clear();
                    httpCode = -101;
                    allocOk = false;
                }
                if (allocOk) {
                    WiFiClient *stream = m_http->getStreamPtr();
                    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[512]);
                    if (!stream || !buf) {
                        outData.clear();
                        httpCode = !stream ? HTTPC_ERROR_CONNECTION_LOST : -101;
                    } else {
                        int remaining = contentLen; // -1 if unknown
                        unsigned long lastDataMs = millis();
                        unsigned int chunks = 0;

                        while ((remaining > 0 || remaining == -1) && (m_http->connected() || stream->available() > 0)) {
                            if (isCanceled && isCanceled()) {
                                outData.clear();
                                httpCode = -105;
                                break;
                            }
                            size_t avail = stream->available();
                            size_t toRead = (avail > 0) ? min<size_t>(avail, 512) : 512;
                            if (remaining > 0 && toRead > static_cast<size_t>(remaining)) {
                                toRead = static_cast<size_t>(remaining);
                            }
                            // Call stream->read() directly even if available() == 0 so WiFiClientSecure advances mbedtls_ssl_read()
                            int bytesRead = stream->read(buf.get(), toRead);
                            if (bytesRead > 0) {
                                size_t nextSize = outData.size() + static_cast<size_t>(bytesRead);
                                if (nextSize > maxBytes) {
                                    Log.warningln("HTTP binary fetch exceeded maxBytes during stream");
                                    outData.clear();
                                    httpCode = -100;
                                    break;
                                }
                                if (nextSize > outData.capacity()) {
                                    size_t growTo = max(nextSize, outData.capacity() * 2);
                                    if (Utils::getDramFree() < growTo + MIN_HEAP_HEADROOM || Utils::getDramMaxBlock() < growTo + 8192) {
                                        Log.warningln("HTTP binary fetch aborted (low heap during stream)");
                                        outData.clear();
                                        httpCode = -101;
                                        break;
                                    }
                                }
                                try {
                                    outData.insert(outData.end(), buf.get(), buf.get() + bytesRead);
                                } catch (const std::bad_alloc &) {
                                    Log.warningln("HTTP binary fetch aborted (OOM during stream)");
                                    outData.clear();
                                    httpCode = -101;
                                    break;
                                }
                                if (remaining > 0) {
                                    remaining -= bytesRead;
                                }
                                lastDataMs = millis();
                                if ((++chunks & 7U) == 0) {
                                    vTaskDelay(1);
                                }
                            } else {
                                if (!stream->connected() && stream->available() <= 0) {
                                    break;
                                }
                                if (millis() - lastDataMs > 8000UL) {
                                    Log.warningln("HTTP binary fetch read timeout (%u/%d B)",
                                                  static_cast<unsigned int>(outData.size()), contentLen);
                                    httpCode = HTTPC_ERROR_READ_TIMEOUT;
                                    break;
                                }
                                vTaskDelay(pdMS_TO_TICKS(10));
                            }
                        }

                        if (httpCode == HTTP_CODE_OK && outData.empty()) {
                            httpCode = -104;
                        } else if (httpCode == HTTP_CODE_OK && contentLen > 0 && remaining > 0) {
                            Log.warningln("HTTP binary fetch truncated (%u/%d B)",
                                          static_cast<unsigned int>(outData.size()), contentLen);
                            outData.clear();
                            httpCode = HTTPC_ERROR_CONNECTION_LOST;
                        } else if (httpCode == HTTP_CODE_OK) {
                            keepOpen = (allowReuse && contentLen > 0 && remaining == 0);
                            if (keepOpen) {
                                m_reuseCount++;
                            }
                            Log.infoln("Fetched %u bytes into RAM (%l ms, reused=%d, dramFree=%u)",
                                       static_cast<unsigned int>(outData.size()),
                                       millis() - reqStart,
                                       wasReused ? 1 : 0,
                                       static_cast<unsigned int>(Utils::getDramFree()));
                        } else {
                            outData.clear();
                        }
                    }
                }
            }
        } else {
            Log.errorln("HTTP binary fetch failed, error code: %d", httpCode);
        }

        m_http->end();
        if (!keepOpen) {
            close();
        }
        if ((httpCode == HTTPC_ERROR_READ_TIMEOUT || httpCode == HTTPC_ERROR_CONNECTION_LOST) &&
            attempt == 0 && !(isCanceled && isCanceled()) && WiFi.status() == WL_CONNECTED) {
            Log.infoln("HTTP binary incomplete for %s (err=%d), retrying fresh connection", m_origin.c_str(), httpCode);
            vTaskDelay(pdMS_TO_TICKS(300));
            if (!openClientForOrigin(origin, isHttps)) {
                return HTTPC_ERROR_CONNECTION_REFUSED;
            }
            continue;
        }
        return httpCode;
    }

    return HTTPC_ERROR_CONNECTION_REFUSED;
}

void TaskFactory::httpBinaryGetTask(
    HttpSession *session,
    const String &url,
    BinaryResponseCallback callback,
    const String &authHeader,
    size_t maxBytes,
    std::shared_ptr<std::atomic<uint32_t>> cancelGen,
    uint32_t expectedGen) {
    auto isCanceled = [&]() -> bool {
        return cancelGen && cancelGen->load() != expectedGen;
    };

    if (isCanceled()) {
        return;
    }

    Log.noticeln("Starting HTTP binary fetch for: %s", url.c_str());
    MainHelper::setCrashBreadcrumb("HTTP:BIN", 0);

    auto data = std::make_shared<std::vector<uint8_t>>();
    int httpCode = HTTPC_ERROR_CONNECTION_REFUSED;
    if (session != nullptr) {
        httpCode = session->getBinary(url, authHeader, maxBytes, isCanceled, *data);
    } else {
        HttpSession localSession;
        httpCode = localSession.getBinary(url, authHeader, maxBytes, isCanceled, *data);
    }

    if (httpCode == -105 || isCanceled()) {
        MainHelper::setCrashBreadcrumb("IDLE", 0);
        return;
    }
    MainHelper::setCrashBreadcrumb("IDLE", 0);

    if (TaskManager::responseQueue != nullptr && callback) {
        Task::ResponseCallback wrapped = [callback, data](int code, const String &) {
            callback(code, data);
        };
        auto *responseData = new (std::nothrow) TaskManager::ResponseData{httpCode, String(""), wrapped};
        if (!responseData || xQueueSend(TaskManager::responseQueue, &responseData, 0) != pdPASS) {
            Log.errorln("Failed to queue binary response");
            delete responseData;
        }
    }
}
