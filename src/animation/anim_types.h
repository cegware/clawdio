#pragma once

#include <stdint.h>

// =============================================================
// Animation Type Definitions
// =============================================================

// --- Animation IDs (matches sprite sheet order) ---
typedef enum : uint8_t {
    ANIM_IDLE = 0,
    ANIM_LOOK_LEFT,
    ANIM_LOOK_RIGHT,
    ANIM_BLINK,
    ANIM_HAPPY_EYES,
    ANIM_CURIOUS,
    ANIM_THINKING,
    ANIM_WORKING,
    ANIM_COMPILING,
    ANIM_READING,
    ANIM_SURPRISED,
    ANIM_COOL,
    ANIM_HAPPY,
    ANIM_JUMPING_JOY,
    ANIM_CELEBRATION,
    ANIM_LOVE,
    ANIM_LOW_TOKENS,
    ANIM_ENDING,
    ANIM_SAD,
    ANIM_OVERLOADED,
    ANIM_ANGRY,
    ANIM_ERROR,
    ANIM_SLEEPING,
    ANIM_YAWNING,
    
    ANIM_COUNT,       // Total number of animations
    ANIM_NONE = 0xFF  // No animation / invalid
} anim_id_t;

// --- Animation Definition ---
typedef struct {
    anim_id_t id;                // Self-reference for lookup
    uint8_t   frame_count;       // Number of frames (typically 8)
    uint16_t  frame_duration_ms; // Duration per frame in ms
    bool      loop;              // true = loop forever, false = play once
    uint8_t   priority;          // 0 = lowest (idle), 255 = highest (error)
    anim_id_t next_anim;         // Animation to play after this one finishes (ANIM_NONE = stay)
    bool      interruptible;     // Can higher-priority anim interrupt this?
} anim_def_t;

// --- Animation Playback State ---
typedef struct {
    anim_id_t current_anim;     // Currently playing animation
    uint8_t   current_frame;    // Current frame index (0 to frame_count-1)
    uint32_t  frame_elapsed_ms; // Time elapsed on current frame
    bool      playing;          // Is animation actively playing?
    bool      finished;         // Has play-once animation finished?
} anim_playback_t;

// --- Animation Queue Entry ---
typedef struct {
    anim_id_t anim_id;
    uint8_t   priority;
} anim_queue_entry_t;

// --- Animation Event (sent from Logic Task) ---
typedef struct {
    anim_id_t requested_anim;   // Which animation to play
    bool      force;            // Force-play even if not interruptible
} anim_event_t;
