#include "anim_task.h"
#include "anim_engine.h"
#include "anim_scheduler.h"
#include "../sprites/sprite_manager.h"
#include "../display/display_engine.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <Arduino.h>

// =============================================================
// Animation Task — Advances animation frames and decodes sprites
// =============================================================

// Frame decode buffer (single frame, used by animation task only)
static uint16_t _decode_buf[SPRITE_WIDTH * SPRITE_HEIGHT];

static void _anim_task_fn(void *param) {
    LOG_ANIM("Animation Task started on Core %d", xPortGetCoreID());
    
    AnimEngine::init();
    AnimScheduler::init();
    SpriteManager::init();
    
    // Decode initial frame
    anim_id_t cur_anim = AnimEngine::get_current_anim();
    uint8_t cur_frame = AnimEngine::get_current_frame();
    SpriteManager::decode_frame(cur_anim, cur_frame, _decode_buf);
    DisplayEngine::update_sprite(_decode_buf);
    
    uint32_t last_tick = millis();
    
    while (true) {
        uint32_t now = millis();
        uint32_t delta = now - last_tick;
        last_tick = now;
        
        // Update animation engine
        AnimEngine::update(delta);
        
        // Update scheduler (auto-blink, random idle)
        AnimScheduler::update(delta);
        
        // If frame changed, decode new frame and push to display engine
        if (AnimEngine::consume_frame_dirty()) {
            cur_anim = AnimEngine::get_current_anim();
            cur_frame = AnimEngine::get_current_frame();
            
            SpriteManager::decode_frame(cur_anim, cur_frame, _decode_buf);
            DisplayEngine::update_sprite(_decode_buf);
        }
        
        vTaskDelay(pdMS_TO_TICKS(ANIM_TICK_MS));
    }
}

void AnimTask::start() {
    xTaskCreatePinnedToCore(
        _anim_task_fn,
        "anim_task",
        STACK_ANIM_TASK,
        nullptr,
        PRIO_ANIM_TASK,
        nullptr,
        CORE_RENDER
    );
}
