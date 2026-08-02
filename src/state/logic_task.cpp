#include "logic_task.h"
#include "state_machine.h"
#include "app_state.h"
#include "../display/contextual_messenger.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <Arduino.h>

// =============================================================
// Logic Task — Evaluates state machine every 500ms
// =============================================================

static void _logic_task_fn(void *param) {
    LOG_STATE("Logic Task started on Core %d", xPortGetCoreID());
    
    StateMachine::init();
    ContextualMessenger::init();
    
    while (true) {
        // Evaluate state transitions
        StateMachine::evaluate();
        ContextualMessenger::tick();
        
        vTaskDelay(pdMS_TO_TICKS(LOGIC_TICK_MS));
    }
}

void LogicTask::start() {
    xTaskCreatePinnedToCore(
        _logic_task_fn,
        "logic_task",
        STACK_LOGIC_TASK,
        nullptr,
        PRIO_LOGIC_TASK,
        nullptr,
        CORE_RENDER
    );
}
