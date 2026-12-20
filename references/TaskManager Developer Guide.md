# TaskManager Developer Guide

This document describes the use of TaskManager and TaskFactory APIs.

## TaskFactory API Documentation

The `TaskFactory` class is responsible for creating tasks that can be executed by the `TaskManager`. It provides factory methods to create different types of tasks, such as HTTP and MQTT tasks and can be extended for other task types.

### Current Methods

#### `createHttpGetTask`

- **Description**: Creates an HTTP task that will perform an HTTP GET request to the specified URL. The task will call the provided callback with the HTTP response.
- **Parameters**:
  - `const String &url`: The URL to which the HTTP request will be made.
  - `Task::ResponseCallback callback`: The callback function that will be called with the HTTP response.
  - `Task::PreProcessCallback preProcess` (optional): A function that will pre-process the response before it is passed to the callback.
- **Returns**: A `std::unique_ptr<Task>` representing the HTTP task.
- **Example**:

  ```cpp
  auto task = TaskFactory::createHttpGetTask(
      "https://example.com/api/data",
      [](int httpCode, const String &response) {
          if (httpCode > 0) {
              Log.infoln("Response: %s", response.c_str());
          } else {
              Log.infoln("HTTP request failed");
          }
      }
  );
  TaskManager::getInstance()->addTask(std::move(task));
  ```

---

#### `createHttpGetBinaryTask`

- **Description**: Asynchronously fetches binary data (such as a JPEG snapshot) into a `std::vector<uint8_t>` in RAM without writing to flash/LittleFS. Supports optional `Authorization` headers, a max byte cap, and a cancellation predicate (`isCanceled`) so stale requests abort cleanly on page/widget switches.
- **Parameters**:
  - `const String &url`: Source HTTP/HTTPS URL.
  - `const String &authHeader`: Optional `Authorization` header (pass `""` if unused).
  - `size_t maxBytes`: Maximum allowed payload size in bytes.
  - `Task::BinaryResponseCallback callback`: Invoked on `loop()` with `(int httpCode, const std::vector<uint8_t> &data)`.
  - `Task::CancelCheck isCanceled` (optional): Checked during streaming; returning `true` cancels the transfer.
- **Returns**: A `std::unique_ptr<Task>` representing the binary HTTP task.

---

#### `createMqttTask`

- **Description**: Creates an MQTT task. This is currently a placeholder and does not contain any actual MQTT logic yet.
- **Parameters**:
  - `const String &topic`: The MQTT topic to subscribe to or publish to.
  - `Task::ResponseCallback callback`: The callback function that will be called with the MQTT response.
- **Returns**: A `std::unique_ptr<Task>` representing the MQTT task.
- **Example**:

  ```cpp
  auto task = TaskFactory::createMqttTask(
      "home/sensor/temperature",
      [](int httpCode, const String &response) {
          // Handle MQTT response
      }
  );
  TaskManager::getInstance()->addTask(std::move(task));
  ```

## TaskManager API Documentation

The `TaskManager` singleton class is responsible for managing and executing tasks. It runs a Core 0 FreeRTOS worker loop with semaphores and queues to execute queued HTTP/HTTPS requests sequentially while keeping Core 1 (`loop()`) responsive. Consecutive queued requests to the same `scheme://host:port` reuse the open TCP/TLS socket (`HttpSession` keep-alive) and tear it down immediately when the origin changes or the queue drains so TLS heap (~40 KB) stays free at idle.

### Methods

#### `getInstance`

- **Description**: Returns the singleton instance of the `TaskManager`.
- **Returns**: A pointer to the `TaskManager` instance.
- **Example**:

  ```cpp
  TaskManager* manager = TaskManager::getInstance();
  ```

---

#### `addTask`

- **Description**: Adds a task to the task queue for execution.
- **Parameters**:
  - `std::unique_ptr<Task> task`: The task to be added to the queue.
- **Returns**: `true` if the task was successfully added to the queue, `false` otherwise.
- **Example**:

  ```cpp
  auto task = TaskFactory::createHttpGetTask(
      "https://example.com/api/data",
      [](int httpCode, const String &response) {
          if (httpCode > 0) {
              Log.infoln("Response: %s", response.c_str());
          } else {
              Log.infoln("HTTP request failed");
          }
      }
  );
  TaskManager::getInstance()->addTask(std::move(task));
  ```

---

#### `processAwaitingTasks`

- **Description**: Processes tasks that are waiting in the queue. This method is called from the mainline loop to ensure tasks are executed.
- **Example**:

  ```cpp
  TaskManager::getInstance()->processAwaitingTasks();
  ```

---

#### `processTaskResponses`

- **Description**: Processes responses from completed tasks. This method is called from the mainline loop to process task responses.
- **Example**:

  ```cpp
  TaskManager::getInstance()->processTaskResponses();
  ```

---

## Example Usage

See the [WeatherWidget](/firmware/src/widgets/weatherwidget/WeatherWidget.cpp) for an example of how to use TaskFactory and TaskManager. The main steps include:

- Optionally create a preProcess callback method to filter or massage the response data prior to being processed for the widget. Dont update core objects in this callback
- Create a callback method to process the http response data (or filtered data) for the widget
- Call TaskFactory::createHttpGetTask to get a Task object (passing url and callbacks)
- Call TaskManager::getInstance()->addTask to add your Task to the queue for processing
