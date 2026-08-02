#include "display_task.h"
#include "display_engine.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <Arduino.h>

// =============================================================
// Display Task — Renders dirty layers at ~30 Hz
// =============================================================

static void _display_task_fn(void *param) {
    LOG_DISP("Display Task started on Core %d", xPortGetCoreID());
    
    // Display engine init is done in main before tasks start
    
    while (true) {
        // Update dynamic animations (gauge modes)
        DisplayEngine::update();

        // Render any dirty layers
        DisplayEngine::render();
        
        // Target ~30 FPS for display refresh
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

void DisplayTask::start() {
    xTaskCreatePinnedToCore(
        _display_task_fn,
        "disp_task",
        STACK_DISPLAY_TASK,
        nullptr,
        PRIO_DISPLAY_TASK,
        nullptr,
        CORE_RENDER
    );
}
