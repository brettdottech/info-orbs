# AGENTS.md

This file provides guidance to AI agents when working with code in this repository.

## What this is

Info Orbs is an ESP32-based physical display device: five small round TFT screens ("orbs", GC9A01 240x240) driven by one ESP32, showing rotating "widgets" (Clock, Weather, Stock, Parqet portfolio, WebData, MQTT, 5-Zone Clock, Matrix, Pomodoro / Desk Timer). Firmware is Arduino/C++ built with PlatformIO. There is no companion app/server — all logic runs on-device, with `OrbsWiFiManager` (a subclass of WiFiManager) providing an in-browser captive portal and persistent LAN web portal for WiFi, settings, and LittleFS file management.

## Build / flash commands

All commands run from the repo root (`platformio.ini` sets `src_dir = firmware/src`, `lib_dir = firmware/lib`, `include_dir = firmware/include`, `data_dir = build/littlefs`).

```bash
pio run                                                      # build default env (infoorbs-v0_3)
pio run -e infoorbs-v0_3x-debug                              # build debug env (esp-prog, -O0 -g)
pio run --target upload --upload-port /dev/ttyUSB0           # flash firmware + LittleFS over serial
```

- **`firmware/config/config.h` is optional and gitignored.** `firmware/config/config_helper.h` (force-included via `-include` in `platformio.ini`) includes `firmware/config/config.h` if present via `__has_include` and then falls back to `firmware/config/config.system.h` for all defaults. To customize compile-time settings locally: `cp firmware/config/config.h.template firmware/config/config.h` and edit it. Because `config.h` is gitignored, an older local `config.h` can silently drift out of sync with current macros — if a build fails with unexpected config symbols, diff local `config.h` against `firmware/config/config.h.template` and `firmware/config/config.system.h`.
- **Widgets** are configured at compile time via `INCLUDE_*` macros (`WIDGET_DISABLED = 0`, `WIDGET_OFF = 1`, `WIDGET_ON = 2` in `Utils.h`) and toggled at runtime via NVS settings in `ConfigManager`; only `ClockWidget` is unconditional (see `registerWidgets()` in `firmware/src/core/widget/WidgetRegistry.cpp`). `WidgetSet` enforces `MAX_WIDGETS` (default `8` in `config.system.h`). Startup widget is selectable via `startWidget` (`DEFAULT_STARTUP_WIDGET`).
- **Pre-build / upload scripts** (`scripts/`): `generate_git_info.py` generates `firmware/include/git_info.h`; `generate_web_assets.py` compiles `firmware/web/` HTML/CSS/JS into embedded C++ headers; `embed_files.py` embeds Nixie clock JPEGs into flash based on `USE_CLOCK_NIXIE`; `copy_files_to_littlefs.py` stages custom clock JPEGs into `build/littlefs` based on `USE_CLOCK_CUSTOM`; `upload_littlefs.py` runs `uploadfs` automatically before `upload`.
- If the local PlatformIO `espressif32` platform package ever fails with `InvalidJSONFile: Could not load broken JSON: .../platforms/espressif32/.piopm`, the cached platform install is corrupted — remove that directory under `~/.platformio/platforms/espressif32` and let `pio run` reinstall it.
- **Upload note**: if flashing fails with `Unable to verify flash chip connection (No serial data received.)` right after "Changing baud rate to 460800", retry at a lower baud rate with `PLATFORMIO_UPLOAD_SPEED=115200 pio run --target upload --upload-port <port>`.
- **CI & linting**: There is no unit test suite. `.github/workflows/platformio.yml` builds with `pio run` both with and without `firmware/config/config.h` on Linux/macOS/Windows. `.github/workflows/mega-linter.yml` + `.mega-linter.yml` run `clang-format` (`.clang-format` at repo root; excludes `firmware/lib/`) and `markdownlint` (auto-applying fixes on pushes and same-repo PRs to `dev`).

## Architecture

**Main loop** (`firmware/src/main.cpp`): `setup()` initializes global FreeRTOS resources, LittleFS, `ConfigManager`, `ScreenManager`, `MainHelper`, buttons, welcome screen, `WifiWidget`, `GlobalTime`, widgets, and the web portal. `loop()` feeds the 60s task watchdog, drives `wifiWidget` until connected, runs `widgetSet->initializeAllWidgetsData()` once, and then round-robins: `globalTime->updateTime()` -> `MainHelper::checkButtons()` -> `widgetSet->updateCurrent()` -> `MainHelper::updateBrightnessByTime()` -> `widgetSet->drawCurrent()` -> `MainHelper::checkCycleWidgets()` -> `wifiManager->process()` -> `TaskManager::processAwaitingTasks()` / `processTaskResponses()`.

**Widget lifecycle**: Every feature (`ClockWidget`, `WeatherWidget`, `StockWidget`, `ParqetWidget`, `WebDataWidget`, `MQTTWidget`, `FiveZoneWidget`, `AmbientWidget`, `TimerWidget` under `firmware/src/widgets/<name>/`) subclasses `Widget` (`firmware/src/core/widget/Widget.h`) and implements `setup()`, `update(bool force)`, `draw(bool force)`, `buttonPressed(uint8_t buttonId, ButtonState state)`, and `getName()`. Widgets register refresh cadence with `addDrawRefreshFrequency()` / `addUpdateRefreshFrequency()` (`TimeFrequency` in `Utils.h`). `WidgetSet` (`firmware/src/core/widget/WidgetSet.cpp`) owns the active list and tracks the current widget.

**Screens**: `ScreenManager` (`firmware/src/core/screenmanager/`) wraps a single `TFT_eSPI` instance and `OpenFontRender` TTF engine, multiplexing 5 physical displays via separate CS pins (`SCREEN_1_CS`..`SCREEN_5_CS`) selected with `selectScreen(index)`. Software dimming (`ScreenManager::setBrightness()`, `Utils::rgb565dim()`) scales drawn RGB565 colors — there is no hardware backlight-enable pin; backlights are wired directly to VCC.

**Async work**: `TaskManager` and `TaskFactory` (`firmware/src/core/utils/`) run HTTP/HTTPS requests sequentially on a Core 0 FreeRTOS worker task (6000-byte stack, guarded by `taskSemaphore`, with request/response queues), driven from `loop()` via `processAwaitingTasks()` and `processTaskResponses()`. `HttpSession` reuses TCP/TLS sockets across same-origin requests; when editing it, always destroy `HTTPClient` (`std::unique_ptr<HTTPClient>`) before freeing `WiFiClient*`, never call `setNoDelay(true)` before `connect()`, keep TLS timeouts short (`10s`), close TLS before `preProcess()` when the next queued origin differs (avoids `-32512` SSL OOM), and guard binary `std::vector` allocations with `try/catch (const std::bad_alloc &)` and `new (std::nothrow)` because Core 1 font loads can transiently dip `maxAllocHeap`. Networked widgets (`WeatherWidget`, `StockWidget`, `ParqetWidget`, `FiveZoneWidget`) should queue requests via `TaskFactory::createHttpGetTask()` rather than making blocking `HTTPClient` calls on `loop()` — see `references/TaskManager Developer Guide.md`. Keep `preProcess` callbacks strictly limited to response filtering (they run on the worker task) and mutate widget state only inside the response `callback` (which runs on `loop()`).

**WebPortal & UI** (`firmware/web/`, `MainHelper.cpp`, `OrbsWiFiManager.h`): Web pages live in `firmware/web/` and are compiled into flash headers by `scripts/generate_web_assets.py`. `OrbsWiFiManager` sets `_paramsInWifi = false` and `setTitle("Info Orbs")` so `/wifi` stays WiFi-only while widget/system settings live on `/param`. Optional HTTP Basic Auth (`PortalAuthHandler`, registered first in `setupWebPortalEndpoints()`) is toggled via `portalAuth` with `portalUser`/`portalPass` and bypassed in AP captive-portal mode. Control & diagnostics endpoints (`/diagnostics.json`, `/button?name=<left|middle|right>&state=<short|medium|long>` returning updated JSON state, `/widget?index=<n>`) power live UI sync and automated device testing.

**ESP32 FreeRTOS & Rendering Pitfalls**:
- `esp_register_freertos_tick_hook_for_cpu` callbacks run inside the tick ISR even when flash cache is disabled (NVS/LittleFS writes): mark them `IRAM_ATTR`, never call non-ISR FreeRTOS APIs (e.g. `xTaskGetCurrentTaskHandle()`), and avoid 64-bit division (`__udivdi3` resides in flash).
- `esp_register_freertos_idle_hook_for_cpu` returning `true` executes `waiti` (~1 ms/tick), so pair idle + tick hooks rather than measuring inter-call `dt` for CPU load.
- Multi-orb widgets (`StockWidget`, `WeatherWidget`, `5ZoneWidget`) use incremental 1-orb-per-loop drawing (`m_dirtyOrbs`) so buttons and WebPortal stay responsive mid-redraw.

**Configuration & persistence**: Compile-time defaults live in `firmware/config/config.system.h` (overridable in `firmware/config/config.h` or `platformio.ini` `build_flags`). Runtime settings are registered with `ConfigManager` (`firmware/src/core/configmanager/`), persisted in ESP32 NVS (`Preferences`), and exposed on the WebPortal — see `references/Widget Developer Guide to config.md` and `references/End User Guide to Config.md`.

**Time**: `GlobalTime` (singleton, `firmware/src/core/globaltime/`) is the single source of truth for local time, syncing UTC via `NTPClient` (`NTP_SERVER`) and resolving UTC offset + automatic DST transitions offline via `TimezoneDb` (489 flash-resident IANA→POSIX TZ rules in `firmware/src/core/globaltime/TimezoneDb.cpp`), falling back to `TIMEZONE_API_URL` (`timeapi.io`) for unlisted zones. Widgets should read time from `GlobalTime` rather than querying NTP directly.

**Translations (i18n)**: Shared UI strings live in `firmware/src/core/i18n/Translations.h/.cpp` (prefixed `t_`); widget-specific strings live in `<Widget>Translations.h/.cpp` inside each widget directory. Access translations via `i18n()` / `i18nStr()`.

**Logging**: Use `ArduinoLog` (`Log.noticeln`, `Log.infoln`, `Log.warningln`, `Log.errorln`, `Log.traceln`) instead of raw `Serial.print` — see `references/Developer Guide to Logging.md`. Always pass `.c_str()` (never `Arduino String` objects) to `%s`, and use `%u` / `%l` rather than `%lu` (ArduinoLog prints a trailing literal `u` for `%lu`).

**Buttons**: Three physical buttons (`BUTTON_LEFT_PIN`, `BUTTON_MIDDLE_PIN`, `BUTTON_RIGHT_PIN`) generate `BTN_SHORT`, `BTN_MEDIUM`, `BTN_LONG`, and `BTN_VERY_LONG` events (`ButtonState` in `firmware/src/core/button/Button.h`). Left/Right short presses cycle widgets; all other presses are forwarded to the current widget's `buttonPressed()` (middle button is aliased as `BUTTON_OK`). A 15-second Left press erases NVS and restarts; holding Middle on boot clears NVS preferences. Upside-down mounting is handled by `ORB_ROTATION`, not by swapping pin numbers.

**Hardware reference**: PCB and schematic sources are under `PCBFiles+Schematics/infoorbs-v0_3/` (KiCad). The display connector only exposes `VCC/GND/CS/DC/RST` — no separate backlight or extra GPIO lines.
