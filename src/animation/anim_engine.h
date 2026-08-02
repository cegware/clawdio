#pragma once

#include "anim_types.h"
#include "../config/config.h"

// =============================================================
// Animation Engine — Core playback, queue, and priority system
// =============================================================

namespace AnimEngine {

    // Initialize the animation engine
    void init();

    // Advance the animation by delta_ms milliseconds
    // Returns true if the current frame changed (display needs update)
    bool update(uint32_t delta_ms);

    // Request an animation to play
    // Respects priority and interruptibility rules
    void play(anim_id_t anim_id, bool force = false);

    // Queue an animation to play after the current one finishes
    void queue(anim_id_t anim_id);

    // Stop current animation and return to idle
    void stop();

    // Get current playback state
    const anim_playback_t* get_playback();

    // Get current animation ID
    anim_id_t get_current_anim();

    // Get current frame index
    uint8_t get_current_frame();

    // Check if a frame change has occurred since last check (and clear the flag)
    bool consume_frame_dirty();

    // Set the "base" animation — the animation to return to after one-shots finish
    // Typically set by the state machine (e.g., IDLE, THINKING, WORKING)
    void set_base_anim(anim_id_t anim_id);

    // Get the base animation
    anim_id_t get_base_anim();

} // namespace AnimEngine
