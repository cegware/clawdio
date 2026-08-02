#include "api_task.h"
#include "api_client.h"
#include "../config/config.h"
#include "../state/app_state.h"
#include "../utils/debug.h"

#include <Arduino.h>

// =============================================================
// API Task — Polls Claude status endpoint periodically
// =============================================================

static void _api_task_fn(void *param) {
    LOG_API("API Task started on Core %d", xPortGetCoreID());
    
    ApiClient::init();
    
    // Wait for WiFi before first poll
    while (g_app_data.wifi_status != APP_WIFI_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    
    while (true) {
        // Fetch status
        bool success = ApiClient::fetch_status();
        
        static int fail_count = 0;
        if (!success) {
            fail_count++;
            LOG_API("Fetch failed (%d), will retry", fail_count);
            if (fail_count >= 3) {
                LOG_API("Multiple failures, resetting discovery");
                ApiClient::reset_discovery();
                fail_count = 0;
            }
        } else {
            fail_count = 0;
        }
        
        // Adaptive polling interval
        uint32_t poll_ms = API_POLL_NORMAL_MS;
        
        if (g_app_data.current_state == STATE_SLEEPING) {
            poll_ms = API_POLL_SLEEP_MS;
        } else if (g_app_data.activity != ACTIVITY_IDLE) {
            poll_ms = API_POLL_ACTIVE_MS;  // Poll faster during activity
        }
        
        vTaskDelay(pdMS_TO_TICKS(poll_ms));
    }
}

void ApiTask::start() {
    xTaskCreatePinnedToCore(
        _api_task_fn,
        "api_task",
        STACK_API_TASK,
        nullptr,
        PRIO_API_TASK,
        nullptr,
        CORE_NETWORK
    );
}
