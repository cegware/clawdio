#include "anim_scheduler.h"
#include "anim_engine.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <Arduino.h>
#include <stdlib.h>

// =============================================================
// Animation Scheduler Implementation
// =============================================================

static bool     _auto_blink_enabled = true;
static bool     _idle_events_enabled = true;
static uint32_t _blink_timer_ms = 0;
static uint32_t _blink_interval_ms = 0;
static uint32_t _idle_timer_ms = 0;
static uint32_t _idle_interval_ms = 0;

// Random idle animations to pick from
static const anim_id_t _idle_animations[] = {
    ANIM_LOOK_LEFT,
    ANIM_LOOK_RIGHT,
    ANIM_CURIOUS,
    ANIM_LOOK_LEFT,   // Weighted: look left/right more often
    ANIM_LOOK_RIGHT,
};
static const uint8_t _idle_anim_count = sizeof(_idle_animations) / sizeof(_idle_animations[0]);

static uint32_t _random_range(uint32_t min_val, uint32_t max_val) {
    return min_val + (esp_random() % (max_val - min_val + 1));
}

static bool _base_is_idle() {
    return AnimEngine::get_base_anim() == ANIM_IDLE;
}

static void _reset_blink_timer() {
    _blink_interval_ms = _base_is_idle() ? _random_range(BLINK_MIN_MS, BLINK_MAX_MS)
                                          : _random_range(ACTIVE_BLINK_MIN_MS, ACTIVE_BLINK_MAX_MS);
    _blink_timer_ms = 0;
}

static void _reset_idle_timer() {
    _idle_interval_ms = _base_is_idle() ? _random_range(IDLE_EVENT_MIN_MS, IDLE_EVENT_MAX_MS)
                                         : _random_range(ACTIVE_IDLE_EVENT_MIN_MS, ACTIVE_IDLE_EVENT_MAX_MS);
    _idle_timer_ms = 0;
}

void AnimScheduler::init() {
    _reset_blink_timer();
    _reset_idle_timer();
    
    LOG_ANIM("Scheduler initialized (blink=%lums, idle=%lums)", 
             _blink_interval_ms, _idle_interval_ms);
}

void AnimScheduler::update(uint32_t delta_ms) {
    anim_id_t current = AnimEngine::get_current_anim();
    anim_id_t base = AnimEngine::get_base_anim();

    // Only interject while the base loop is actually what's showing —
    // otherwise we'd stack on top of a one-shot that's already playing.
    bool base_is_showing = (current == base);
    bool is_idle = (base == ANIM_IDLE);
    bool is_active_loop = (base == ANIM_THINKING || base == ANIM_READING ||
                            base == ANIM_WORKING || base == ANIM_COMPILING);
    // Curious/look-around reads as "pondering" — fits THINKING/READING, but
    // not the mechanical WORKING/COMPILING loops, so those only get blink.
    bool allow_look_around = is_idle || base == ANIM_THINKING || base == ANIM_READING;

    bool can_blink = base_is_showing && (is_idle || is_active_loop);
    bool can_look_around = base_is_showing && allow_look_around;

    // --- Auto-blink ---
    if (_auto_blink_enabled && can_blink) {
        _blink_timer_ms += delta_ms;

        if (_blink_timer_ms >= _blink_interval_ms) {
            AnimEngine::play(ANIM_BLINK, !is_idle);
            _reset_blink_timer();
            LOG_ANIM("Auto-blink triggered");
        }
    }

    // --- Random idle events ---
    if (_idle_events_enabled && can_look_around) {
        _idle_timer_ms += delta_ms;

        if (_idle_timer_ms >= _idle_interval_ms) {
            uint8_t idx = esp_random() % _idle_anim_count;
            anim_id_t pick = _idle_animations[idx];
            AnimEngine::play(pick, !is_idle);
            _reset_idle_timer();
            LOG_ANIM("Idle event: %d", pick);
        }
    }

    // Reset each timer only once its own gate closes, so it starts fresh
    // the next time that particular micro-animation becomes eligible again.
    if (!can_blink) _blink_timer_ms = 0;
    if (!can_look_around) _idle_timer_ms = 0;
}

void AnimScheduler::set_auto_blink(bool enabled) {
    _auto_blink_enabled = enabled;
    if (enabled) _reset_blink_timer();
}

void AnimScheduler::set_idle_events(bool enabled) {
    _idle_events_enabled = enabled;
    if (enabled) _reset_idle_timer();
}

void AnimScheduler::reset() {
    _reset_blink_timer();
    _reset_idle_timer();
}
