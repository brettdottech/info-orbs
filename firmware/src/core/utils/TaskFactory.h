#ifndef TASK_FACTORY_H
#define TASK_FACTORY_H

#include "TaskManager.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <memory>
#include <vector>

// Reusable HTTP/HTTPS session owned by a TaskManager worker for the duration of a queue drain.
// Reuses the underlying TCP/TLS socket across consecutive requests to the same scheme://host:port
// and frees the client + ~40 KB TLS buffer immediately on host change or when the queue drains.
class HttpSession {
public:
    HttpSession() = default;
    ~HttpSession() { close(); }

    HttpSession(const HttpSession &) = delete;
    HttpSession &operator=(const HttpSession &) = delete;

    int get(const String &url, String &response, bool keepAliveHint = true);
    int getBinary(
        const String &url,
        const String &authHeader,
        size_t maxBytes,
        const std::function<bool()> &isCanceled,
        std::vector<uint8_t> &outData);
    void close();
    static String extractOrigin(const String &url);

private:
    static void waitForTlsHeap();
    static bool isTruncatedJson(const String &body);
    bool openClientForOrigin(const String &origin, bool isHttps);

    std::unique_ptr<HTTPClient> m_http;
    WiFiClient *m_client = nullptr;
    String m_origin;
    uint32_t m_reuseCount = 0;
};

// Implementation of make_unique for older C++ standards
template <typename T, typename... Args>
std::unique_ptr<T> make_unique(Args &&...args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

class TaskFactory {
public:
    static std::unique_ptr<Task> createHttpGetTask(const String &url, Task::ResponseCallback callback, Task::PreProcessCallback preProcess = nullptr) {
        return make_unique<Task>(
            url, callback, [url, callback, preProcess](HttpSession *session) { TaskFactory::httpGetTask(session, url, callback, preProcess); }, preProcess);
    }

    using BinaryResponseCallback = std::function<void(int httpCode, std::shared_ptr<std::vector<uint8_t>> data)>;

    static std::unique_ptr<Task> createHttpBinaryGetTask(
        const String &url,
        BinaryResponseCallback callback,
        const String &authHeader = "",
        size_t maxBytes = 49152,
        std::shared_ptr<std::atomic<uint32_t>> cancelGen = nullptr,
        uint32_t expectedGen = 0) {
        return make_unique<Task>(
            url, nullptr, [url, callback, authHeader, maxBytes, cancelGen, expectedGen](HttpSession *session) {
                TaskFactory::httpBinaryGetTask(session, url, callback, authHeader, maxBytes, cancelGen, expectedGen);
            },
            nullptr);
    }

    static std::unique_ptr<Task> createMqttTask(const String &topic, Task::ResponseCallback callback) {
        return make_unique<Task>(
            topic, callback, [](HttpSession *) {
                // Placeholder for MQTT task execution logic
            },
            nullptr);
    }

    // Declare the HTTP task methods
    static void httpGetTask(HttpSession *session, const String &url, Task::ResponseCallback callback, Task::PreProcessCallback preProcess);
    static void httpBinaryGetTask(
        HttpSession *session,
        const String &url,
        BinaryResponseCallback callback,
        const String &authHeader,
        size_t maxBytes,
        std::shared_ptr<std::atomic<uint32_t>> cancelGen = nullptr,
        uint32_t expectedGen = 0);
};

#endif // TASK_FACTORY_H
