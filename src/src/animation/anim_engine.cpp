#include "anim_engine.h"
#include "anim_registry.h"
#include "../utils/debug.h"

// =============================================================
// Animation Engine Implementation
// =============================================================

// --- Internal State ---
static anim_playback_t _playback;
static anim_id_t       _base_anim = ANIM_IDLE;
static bool            _frame_dirty = false;

// Animation queue (circular buffer)
static anim_queue_entry_t _queue[ANIM_QUEUE_SIZE];
static uint8_t            _queue_head = 0;
static uint8_t            _queue_tail = 0;
static uint8_t            _queue_count = 0;

// --- Queue helpers ---

static bool _queue_push(anim_id_t anim_id, uint8_t priority) {
    if (_queue_count >= ANIM_QUEUE_SIZE) {
        // Queue full — drop lowest priority entry
        uint8_t min_pri = 255;
        uint8_t min_idx = 0;
        for (uint8_t i = 0; i < ANIM_QUEUE_SIZE; i++) {
            uint8_t idx = (_queue_head + i) % ANIM_QUEUE_SIZE;
            if (_queue[idx].priority < min_pri) {
                min_pri = _queue[idx].priority;
                min_idx = idx;
            }
        }
        if (priority <= min_pri) return false;  // New entry is also low priority
        // Overwrite the lowest priority entry
        _queue[min_idx] = { anim_id, priority };
        return true;
    }
    
    _queue[_queue_tail] = { anim_id, priority };
    _queue_tail = (_queue_tail + 1) % ANIM_QUEUE_SIZE;
    _queue_count++;
    return true;
}

static bool _queue_pop(anim_queue_entry_t *entry) {
    if (_queue_count == 0) return false;
    
    // Pop highest priority entry
    uint8_t max_pri = 0;
    uint8_t max_idx = _queue_head;
    uint8_t max_offset = 0;
    
    for (uint8_t i = 0; i < _queue_count; i++) {
        uint8_t idx = (_queue_head + i) % ANIM_QUEUE_SIZE;
        if (_queue[idx].priority >= max_pri) {
            max_pri = _queue[idx].priority;
            max_idx = idx;
            max_offset = i;
        }
    }
    
    *entry = _queue[max_idx];
    
    // Remove entry by shifting remaining items
    for (uint8_t i = max_offset; i < _queue_count - 1; i++) {
        uint8_t from = (_queue_head + i + 1) % ANIM_QUEUE_SIZE;
        uint8_t to   = (_queue_head + i) % ANIM_QUEUE_SIZE;
        _queue[to] = _queue[from];
    }
    
    _queue_count--;
    if (_queue_count == 0) {
        _queue_head = 0;
        _queue_tail = 0;
    } else {
        _queue_tail = (_queue_head + _queue_count) % ANIM_QUEUE_SIZE;
    }
    
    return true;
}

static void _queue_clear() {
    _queue_head = 0;
    _queue_tail = 0;
    _queue_count = 0;
}

// --- Start playing a specific animation ---
static void _start_anim(anim_id_t anim_id) {
    const anim_def_t *def = AnimRegistry::get(anim_id);
    if (def == nullptr) return;
    
    _playback.current_anim = anim_id;
    _playback.current_frame = 0;
    _playback.frame_elapsed_ms = 0;
    _playback.playing = true;
    _playback.finished = false;
    _frame_dirty = true;
    
    LOG_ANIM("Playing: %d (pri=%d, loop=%d)", anim_id, def->priority, def->loop);
}

// --- Public API ---

void AnimEngine::init() {
    _playback.current_anim = ANIM_IDLE;
    _playback.current_frame = 0;
    _playback.frame_elapsed_ms = 0;
    _playback.playing = true;
    _playback.finished = false;
    
    _base_anim = ANIM_IDLE;
    _frame_dirty = true;
    _queue_clear();
    
    LOG_ANIM("Animation Engine initialized");
}

bool AnimEngine::update(uint32_t delta_ms) {
    if (!_playback.playing) return false;
    
    const anim_def_t *def = AnimRegistry::get(_playback.current_anim);
    if (def == nullptr) return false;
    
    _playback.frame_elapsed_ms += delta_ms;
    
    // Check if it's time to advance to next frame
    if (_playback.frame_elapsed_ms >= def->frame_duration_ms) {
        _playback.frame_elapsed_ms -= def->frame_duration_ms;
        _playback.current_frame++;
        
        if (_playback.current_frame >= def->frame_count) {
            if (def->loop) {
                // Loop: restart from frame 0
                _playback.current_frame = 0;
            } else {
                // Play-once: animation finished
                _playback.current_frame = def->frame_count - 1;  // Hold last frame
                _playback.finished = true;
                _playback.playing = false;
                
                LOG_ANIM("Finished: %d", _playback.current_anim);
                
                // Check for chained next animation
                if (def->next_anim != ANIM_NONE) {
                    _start_anim(def->next_anim);
                } else {
                    // Check queue for pending animations
                    anim_queue_entry_t next;
                    if (_queue_pop(&next)) {
                        _start_anim(next.anim_id);
                    } else {
                        // Return to base animation
                        _start_anim(_base_anim);
                    }
                }
            }
        }
        
        _frame_dirty = true;
        return true;
    }
    
    return false;
}

void AnimEngine::play(anim_id_t anim_id, bool force) {
    if (anim_id >= ANIM_COUNT) return;
    
    const anim_def_t *new_def = AnimRegistry::get(anim_id);
    const anim_def_t *cur_def = AnimRegistry::get(_playback.current_anim);
    
    if (new_def == nullptr) return;
    
    // Same animation already playing? Skip unless it's a play-once that finished
    if (anim_id == _playback.current_anim && _playback.playing) return;
    
    if (!force && cur_def != nullptr) {
        // Check if current animation can be interrupted
        if (!cur_def->interruptible && _playback.playing) {
            // Can't interrupt — queue it if higher priority
            if (new_def->priority > cur_def->priority) {
                _queue_push(anim_id, new_def->priority);
                LOG_ANIM("Queued: %d (current %d not interruptible)", anim_id, _playback.current_anim);
            }
            return;
        }
        
        // Check priority — only play if higher or equal priority
        if (new_def->priority < cur_def->priority && _playback.playing) {
            return;  // Current animation has higher priority
        }
    }
    
    _start_anim(anim_id);
}

void AnimEngine::queue(anim_id_t anim_id) {
    const anim_def_t *def = AnimRegistry::get(anim_id);
    if (def == nullptr) return;
    
    _queue_push(anim_id, def->priority);
}

void AnimEngine::stop() {
    _queue_clear();
    _start_anim(_base_anim);
}

const anim_playback_t* AnimEngine::get_playback() {
    return &_playback;
}

anim_id_t AnimEngine::get_current_anim() {
    return _playback.current_anim;
}

uint8_t AnimEngine::get_current_frame() {
    return _playback.current_frame;
}

bool AnimEngine::consume_frame_dirty() {
    if (_frame_dirty) {
        _frame_dirty = false;
        return true;
    }
    return false;
}

void AnimEngine::set_base_anim(anim_id_t anim_id) {
    if (anim_id >= ANIM_COUNT) return;
    _base_anim = anim_id;
    LOG_ANIM("Base animation set to: %d", anim_id);
}

anim_id_t AnimEngine::get_base_anim() {
    return _base_anim;
}
