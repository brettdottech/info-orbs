#ifndef TASK_MANAGER_H
#define TASK_MANAGER_H

#include <Arduino.h>
#include <ArduinoLog.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <functional>
#include <memory>

// Forward declarations to avoid circular dependencies and heavy header includes
class TaskManager;
class HttpSession;

// Define the Task class
class Task {
public:
    using ResponseCallback = std::function<void(int httpCode, const String &response)>;
    using PreProcessCallback = std::function<void(int httpCode, String &response)>;
    using TaskExecCallback = std::function<void(HttpSession *session)>;

    Task(const String &url, ResponseCallback callback, TaskExecCallback taskExec, PreProcessCallback preProcess = nullptr)
        : url(url), callback(callback), preProcessResponse(preProcess), taskExec(taskExec) {}

    String url;
    ResponseCallback callback;
    PreProcessCallback preProcessResponse;
    TaskExecCallback taskExec; // Required

    // Virtual destructor for proper cleanup
    virtual ~Task() = default;
};

class TaskManager {
public:
    using ResponseCallback = Task::ResponseCallback;
    using PreProcessCallback = Task::PreProcessCallback;
    using TaskExecCallback = Task::TaskExecCallback;

    struct TaskParams {
        String url;
        ResponseCallback callback;
        PreProcessCallback preProcessResponse;
        TaskExecCallback taskExec; // Required
    };

    // Make ResponseData public
    struct ResponseData {
        int httpCode;
        String response;
        ResponseCallback callback;
    };

    static TaskManager *getInstance();
    bool addTask(std::unique_ptr<Task> task, bool highPriority = false);
    bool promoteTask(const String &url);
    static bool peekNextUrl(String &outUrl);
    void processAwaitingTasks();
    void processTaskResponses();

    // Declare static members
    static std::atomic<uint32_t> activeRequests;
    static std::atomic<uint32_t> maxConcurrentRequests;
    static QueueHandle_t requestQueue;
    static QueueHandle_t responseQueue;
    static SemaphoreHandle_t requestQueueMutex;

    // Add destructor
    ~TaskManager() {
        if (requestQueue != nullptr) {
            TaskParams *params = nullptr;
            while (xQueueReceive(requestQueue, &params, 0) == pdPASS) {
                delete params;
                taskParamsCount--;
            }
            vQueueDelete(requestQueue);
            requestQueue = nullptr;
        }
        if (responseQueue != nullptr) {
            ResponseData *resp = nullptr;
            while (xQueueReceive(responseQueue, &resp, 0) == pdPASS) {
                delete resp;
            }
            vQueueDelete(responseQueue);
            responseQueue = nullptr;
        }
        if (instance == this) {
            instance = nullptr;
        }
    }

    // Add a debug function to check for leaks
    static void checkForLeaks() {
        int count = taskParamsCount.load();
        Log.noticeln("Current TaskParams count: %d", count);
        if (count != 0) {
            Log.warningln("Potential memory leak detected!");
        }
    }

private:
    TaskManager();

    static TaskManager *instance;

    static const uint16_t STACK_SIZE = 8192;
    static const UBaseType_t TASK_PRIORITY = 1;
    static const UBaseType_t REQUEST_QUEUE_SIZE = 32;
    static const UBaseType_t REQUEST_QUEUE_ITEM_SIZE = sizeof(TaskParams *);
    static const UBaseType_t RESPONSE_QUEUE_SIZE = 32;
    static const UBaseType_t RESPONSE_QUEUE_ITEM_SIZE = sizeof(ResponseData *);
    static const TickType_t QUEUE_CHECK_DELAY = pdMS_TO_TICKS(100); // 100ms between queue checks
    bool isUrlInQueue(const String &url, bool promoteToFront = false);
    static void workerTaskEntry(void *pvParameters);
    static TaskHandle_t workerTaskHandle;
    static std::atomic<int> taskParamsCount;
};

#endif // TASK_MANAGER_H
