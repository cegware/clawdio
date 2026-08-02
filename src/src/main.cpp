#include <Arduino.h>

#include "config/config.h"
#include "utils/debug.h"

// Subsystem includes
#include "display/display_engine.h"
#include "display/display_task.h"
#include "animation/anim_task.h"
#include "state/logic_task.h"
#include "wifi/wifi_task.h"
#include "api/api_task.h"
#include "state/app_state.h"

// =============================================================
// Claude Code Desktop Companion — Main Entry Point
// =============================================================
//
// Boot Sequence:
//   1. Serial debug init
//   2. Display engine init (GC9A01, gauge, text)
//   3. Show boot screen
//   4. Launch FreeRTOS tasks (pinned to cores)
//   5. Arduino loop() is unused (all work in tasks)
//
// Task Architecture:
//   Core 0: WiFi Task, API Task
//   Core 1: Logic Task, Animation Task, Display Task
// =============================================================

void setup() {
    // 1. Debug serial
    DBG_INIT(115200);
    LOG_MAIN("=== Claude Code Companion ===");
    LOG_MAIN("Firmware v1.0.0");
    LOG_MAIN("ESP32 Super Mini + GC9A01 240x240");
    LOG_MAIN("Free heap: %d bytes", ESP.getFreeHeap());
    
    // 2. Initialize display engine (includes GC9A01 init)
    LOG_MAIN("Initializing display...");
    DisplayEngine::init();
    
    // 3. Show boot screen
    LOG_MAIN("Playing boot animation...");
    DisplayEngine::play_boot_animation();
    
    // Set initial UI state
    DisplayEngine::update_notification(L("Conectando...", "Connecting..."));
    DisplayEngine::update_gauge(0.0f);
    DisplayEngine::update_percentage_text("0%");
    DisplayEngine::update_wifi_icon(0);
    
    LOG_MAIN("Free heap after display: %d bytes", ESP.getFreeHeap());
    
    // 4. Launch tasks
    LOG_MAIN("Starting FreeRTOS tasks...");
    
    // Core 1 tasks (rendering pipeline)
    DisplayTask::start();
    AnimTask::start();
    LogicTask::start();
    
    // Core 0 tasks (network)
    WiFiTask::start();
    ApiTask::start();
    
    LOG_MAIN("All tasks started");
    LOG_MAIN("Free heap after tasks: %d bytes", ESP.getFreeHeap());
    LOG_MAIN("=== Boot complete ===");
}

void loop() {
    // All work happens in FreeRTOS tasks
    // loop() just sleeps to avoid watchdog resets
    vTaskDelay(pdMS_TO_TICKS(1000));
}
