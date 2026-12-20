#include "TaskManager.h"
#include "GlobalResources.h"
#include "TaskFactory.h"
#include "Utils.h"
#include <ArduinoLog.h>
#include <HTTPClient.h>
#include <exception>
#include <memory>

TaskManager *TaskManager::instance = nullptr;
QueueHandle_t TaskManager::requestQueue = nullptr;
QueueHandle_t TaskManager::responseQueue = nullptr;
SemaphoreHandle_t TaskManager::requestQueueMutex = nullptr;
std::atomic<uint32_t> TaskManager::activeRequests{0};
std::atomic<uint32_t> TaskManager::maxConcurrentRequests{0};
std::atomic<int> TaskManager::taskParamsCount{0};
TaskHandle_t TaskManager::workerTaskHandle = nullptr;

TaskManager::TaskManager() {
    if (!requestQueueMutex) {
        requestQueueMutex = xSemaphoreCreateMutex();
    }
    if (!requestQueue) {
        requestQueue = xQueueCreate(REQUEST_QUEUE_SIZE, REQUEST_QUEUE_ITEM_SIZE);
        if (!requestQueue) {
            Log.errorln("Failed to create TaskManager requestQueue");
        }
    }
    if (!responseQueue) {
        responseQueue = xQueueCreate(RESPONSE_QUEUE_SIZE, RESPONSE_QUEUE_ITEM_SIZE);
        if (!responseQueue) {
            Log.errorln("Failed to create TaskManager responseQueue");
        }
    }
}

TaskManager *TaskManager::getInstance() {
    if (!instance) {
        instance = new TaskManager();
    }
    return instance;
}

bool TaskManager::addTask(std::unique_ptr<Task> task, bool highPriority) {
    if (!task || !requestQueue) {
        return false;
    }

    if (requestQueueMutex && xSemaphoreTake(requestQueueMutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return false;
    }

    if (isUrlInQueue(task->url, highPriority)) {
        if (requestQueueMutex) {
            xSemaphoreGive(requestQueueMutex);
        }
        if (highPriority) {
            Log.infoln("Promoted queued task to front: %s", task->url.c_str());
        } else {
            Log.errorln("Duplicate Task. Task already in the queue to waiting to be processed.");
        }
        return false;
    }

    auto *params = new (std::nothrow) TaskParams{task->url, task->callback, task->preProcessResponse, task->taskExec};
    if (!params) {
        if (requestQueueMutex) {
            xSemaphoreGive(requestQueueMutex);
        }
        Log.errorln("TaskParams OOM");
        return false;
    }
    taskParamsCount++; // Increment the count
#ifdef TASKMANAGER_DEBUG
    Log.noticeln("TaskParams created: %d", taskParamsCount.load());
#endif

    BaseType_t queued = highPriority ? xQueueSendToFront(requestQueue, &params, 0)
                                     : xQueueSend(requestQueue, &params, 0);
    if (requestQueueMutex) {
        xSemaphoreGive(requestQueueMutex);
    }
    if (queued != pdPASS) {
        delete params;
        taskParamsCount--;
#ifdef TASKMANAGER_DEBUG
        Log.noticeln("TaskParams deleted (queue full): %d", taskParamsCount.load());
#endif
        return false;
    }

    if (workerTaskHandle != nullptr) {
        xTaskNotifyGive(workerTaskHandle);
    }

    return true;
}

bool TaskManager::promoteTask(const String &url) {
    if (!requestQueue) {
        return false;
    }
    if (requestQueueMutex && xSemaphoreTake(requestQueueMutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return false;
    }
    bool promoted = isUrlInQueue(url, true);
    if (requestQueueMutex) {
        xSemaphoreGive(requestQueueMutex);
    }
    return promoted;
}

bool TaskManager::peekNextUrl(String &outUrl) {
    outUrl = "";
    if (!requestQueue) {
        return false;
    }
    if (requestQueueMutex && xSemaphoreTake(requestQueueMutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return false;
    }
    bool ok = false;
    TaskParams *nextParams = nullptr;
    if (xQueuePeek(requestQueue, &nextParams, 0) == pdPASS && nextParams != nullptr) {
        outUrl = nextParams->url;
        ok = true;
    }
    if (requestQueueMutex) {
        xSemaphoreGive(requestQueueMutex);
    }
    return ok;
}

void TaskManager::workerTaskEntry(void *pvParameters) {
    (void) pvParameters;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));

        TaskParams *current = nullptr;
        if (requestQueue != nullptr &&
            (!requestQueueMutex || xSemaphoreTake(requestQueueMutex, pdMS_TO_TICKS(100)) == pdTRUE)) {
            if (xQueueReceive(requestQueue, &current, 0) != pdPASS) {
                current = nullptr;
            }
            if (requestQueueMutex) {
                xSemaphoreGive(requestQueueMutex);
            }
        }
        if (current == nullptr) {
            continue;
        }

        Utils::setBusy(true);
        uint32_t currentActive = ++activeRequests;
        uint32_t maxSeen = maxConcurrentRequests.load();
        while (currentActive > maxSeen && !maxConcurrentRequests.compare_exchange_weak(maxSeen, currentActive)) {
        }

        const uint32_t batchFreeBefore = Utils::getDramFree();
        const uint32_t batchTotalBefore = Utils::getDramTotal();

        {
            HttpSession session;
            while (current != nullptr) {
#ifdef TASKMANAGER_DEBUG
                Log.noticeln("Processing request: %s (Remaining in queue: %u)",
                             current->url.c_str(),
                             static_cast<unsigned int>(uxQueueMessagesWaiting(requestQueue)));
#endif
                try {
                    if (current->taskExec) {
                        current->taskExec(&session);
                    }
                } catch (const std::exception &e) {
                    Log.errorln("Core 0 task exception (%s): %s (dramFree=%u, dramMax=%u)",
                                current->url.c_str(), e.what(),
                                Utils::getDramFree(), Utils::getDramMaxBlock());
                    session.close();
                } catch (...) {
                    Log.errorln("Core 0 task unknown exception (%s) (dramFree=%u, dramMax=%u)",
                                current->url.c_str(),
                                Utils::getDramFree(), Utils::getDramMaxBlock());
                    session.close();
                }
                delete current;
                taskParamsCount--;

                current = nullptr;
                if (requestQueue != nullptr &&
                    (!requestQueueMutex || xSemaphoreTake(requestQueueMutex, pdMS_TO_TICKS(100)) == pdTRUE)) {
                    if (xQueueReceive(requestQueue, &current, 0) != pdPASS) {
                        current = nullptr;
                    }
                    if (requestQueueMutex) {
                        xSemaphoreGive(requestQueueMutex);
                    }
                }
                if (current != nullptr) {
                    // Brief yield so loop() can process & free the previous response before starting the next fetch
                    vTaskDelay(pdMS_TO_TICKS(10));
                }
            }
            // session destructor closes any open keep-alive socket and frees TLS heap here
        }

        activeRequests--;
        Utils::setBusy(false);

        const int32_t dFree = static_cast<int32_t>(Utils::getDramFree()) - static_cast<int32_t>(batchFreeBefore);
        const int32_t dTotal = static_cast<int32_t>(Utils::getDramTotal()) - static_cast<int32_t>(batchTotalBefore);
        if (dTotal != 0 || dFree < -256) {
            Log.infoln("TASK_EXEC batch DRAM delta: dFree=%d, dTotal=%d (dramFree=%u, dramTotal=%u)",
                       static_cast<int>(dFree), static_cast<int>(dTotal),
                       Utils::getDramFree(), Utils::getDramTotal());
        }
    }
}

void TaskManager::processAwaitingTasks() {
    if (!requestQueue) {
        return;
    }

    if (uxQueueMessagesWaiting(requestQueue) == 0) {
        return; // No requests in queue
    }

    if (workerTaskHandle == nullptr) {
        BaseType_t result = xTaskCreatePinnedToCore(
            workerTaskEntry,
            "TASK_EXEC",
            STACK_SIZE,
            nullptr,
            TASK_PRIORITY,
            &workerTaskHandle,
            0);
        if (result != pdPASS) {
            workerTaskHandle = nullptr;
            Log.errorln("Failed to create persistent TASK_EXEC worker");
            return;
        }
    }

    xTaskNotifyGive(workerTaskHandle);
}

void TaskManager::processTaskResponses() {
    if (!responseQueue) {
        return;
    }

#ifdef TASKMANAGER_DEBUG
    // Periodically check for TaskParams leaks
    static unsigned long lastLeakCheck = 0;
    if (millis() - lastLeakCheck > 30000) { // Check every 30 seconds
        TaskManager::checkForLeaks();
        lastLeakCheck = millis();
    }
#endif

    if (uxQueueMessagesWaiting(responseQueue) == 0) {
        return;
    }

    ResponseData *responseData;
    while (xQueueReceive(responseQueue, &responseData, 0) == pdPASS) {
        if (responseData) {
            try {
                if (responseData->callback) {
                    responseData->callback(responseData->httpCode, responseData->response);
                }
            } catch (const std::exception &e) {
                Log.errorln("Response callback exception: %s", e.what());
            } catch (...) {
                Log.errorln("Response callback unknown exception");
            }
            delete responseData; // Ensure the object is deleted after processing
        }
    }
}

bool TaskManager::isUrlInQueue(const String &url, bool promoteToFront) {
    if (!requestQueue) {
        return false;
    }

    bool found = false;
    TaskParams *promoted = nullptr;
    UBaseType_t queueLength = uxQueueMessagesWaiting(requestQueue);
    for (UBaseType_t i = 0; i < queueLength; i++) {
        TaskParams *taskParams = nullptr;
        if (xQueueReceive(requestQueue, &taskParams, 0) == pdPASS) {
            if (taskParams && taskParams->url == url) {
                found = true;
                if (promoteToFront && !promoted) {
                    promoted = taskParams;
                    continue;
                }
            }
            if (xQueueSend(requestQueue, &taskParams, 0) != pdPASS) {
                delete taskParams;
                taskParamsCount--;
            }
        }
    }
    if (promoted) {
        if (xQueueSendToFront(requestQueue, &promoted, 0) != pdPASS) {
            delete promoted;
            taskParamsCount--;
        }
    }
    return found;
}
