#pragma once

#include "anim_types.h"

// =============================================================
// Animation Scheduler — Auto-blink & Random Idle Events
// =============================================================

namespace AnimScheduler {

    // Initialize scheduler with random seed
    void init();

    // Update scheduler — call every animation tick
    // Will inject blink/idle animations when appropriate
    void update(uint32_t delta_ms);

    // Enable/disable auto-blink
    void set_auto_blink(bool enabled);

    // Enable/disable random idle events
    void set_idle_events(bool enabled);

    // Reset timers (call when state changes to non-idle)
    void reset();

} // namespace AnimScheduler
