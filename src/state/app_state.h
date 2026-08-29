#pragma once

#include <stdint.h>
#include <string.h>
#include "../animation/anim_types.h"

// =============================================================
// Application State — Shared data structures
// =============================================================

// --- App States ---
typedef enum : uint8_t {
    STATE_BOOT = 0,
    STATE_WIFI_SETUP,
    STATE_CONNECTING_WIFI,
    STATE_WIFI_FAILED,
    STATE_IDLE,
    STATE_THINKING,
    STATE_READING,
    STATE_WORKING,
    STATE_COMPILING,
    STATE_ANSWER_FINISHED,
    STATE_LOW_TOKENS,
    STATE_SAD,
    STATE_ENDING,
    STATE_OVERLOADED,
    STATE_ERROR,
    STATE_RATE_LIMITED,
    STATE_LOGIN_REQUIRED,
    STATE_SLEEPING,
    STATE_YAWNING,
    STATE_CELEBRATION,
    STATE_HAPPY,
    STATE_LOVE,
    STATE_COOL,
    
    STATE_COUNT
} app_state_t;

// --- Claude API Activity Types ---
typedef enum : uint8_t {
    ACTIVITY_IDLE = 0,
    ACTIVITY_THINKING,
    ACTIVITY_READING,
    ACTIVITY_WRITING,
    ACTIVITY_BUILDING,
    ACTIVITY_ERROR,
    ACTIVITY_RATE_LIMIT,
    ACTIVITY_DONE,
    ACTIVITY_LOGIN_REQUIRED,
    ACTIVITY_UNKNOWN
} activity_t;

// --- WiFi Status ---
typedef enum : uint8_t {
    APP_WIFI_OFF = 0,
    APP_WIFI_NEEDS_SETUP,
    APP_WIFI_CONNECTING,
    APP_WIFI_CONNECTED,
    APP_WIFI_FAILED
} wifi_status_t;

// --- Token Data (from API) ---
typedef struct {
    uint8_t  session_pct;       // 's': session 5h usage (0-100)
    uint32_t session_reset_min; // 'sr': minutes until 5h reset
    uint8_t  weekly_pct;        // 'w': weekly 7d usage (0-100)
    uint32_t weekly_reset_min;  // 'wr': minutes until 7d reset
    uint32_t poll_interval_sec; // 'pi': polling interval
    bool     valid;             // 'ok': valid auth/connection
    bool     stale;             // 'st': data is old but reused
    bool     fresh;             // Has been updated since last read
    char     source[8];         // 'src': "jsonl" or "api"
    // Usage-% thresholds that drive STATE_LOW_TOKENS/SAD/ENDING (see
    // state_machine.cpp). Sent by the daemon as 'twp'/'tlp'/'tcp', GUI-
    // configurable (Settings page); default to config.h's TOKEN_*_PCT
    // when the daemon doesn't send them (e.g. the CLI).
    uint8_t  warning_pct;       // 'twp': >= this -> LOW_TOKENS
    uint8_t  low_pct;           // 'tlp': >= this -> SAD
    uint8_t  critical_pct;      // 'tcp': >= this -> ENDING/OVERLOADED
} token_data_t;

// --- Shared App Data (protected by mutex) ---
typedef struct {
    app_state_t   current_state;
    app_state_t   previous_state;
    wifi_status_t wifi_status;
    activity_t    activity;
    token_data_t  tokens;
    uint32_t      last_activity_ms;    // Timestamp of last non-idle activity
    uint32_t      last_api_update_ms;  // Timestamp of last successful API poll
    bool          first_message_today; // Flag for LOVE animation trigger
    bool          weekly_reset;        // Flag for CELEBRATION trigger
    char          last_error[64];      // Last error message from API
    char          activity_detail[32]; // 'det': what Claude's actually doing
                                        // (e.g. "Lendo main.py"), shown instead
                                        // of canned messages when non-empty
    char          lang[3];             // 'lang': UI language, "pt" or "en"
                                        // (matches daemon GUI's codes exactly)
} app_data_t;

// --- Global shared data instance ---
extern app_data_t g_app_data;

// --- Bilingual string helper ---
// Returns `en` if g_app_data.lang == "en", else `pt` (PT is the default/
// fallback — matches this project's Portuguese-first default, and covers
// payloads that omit "lang" entirely, e.g. from the CLI).
inline const char* L(const char* pt, const char* en) {
    return (strcmp(g_app_data.lang, "en") == 0) ? en : pt;
}

// --- State → Animation mapping ---
typedef struct {
    app_state_t state;
    anim_id_t   primary_anim;
    anim_id_t   enter_anim;    // One-shot on state entry (ANIM_NONE = skip)
    uint8_t     backlight;     // Backlight brightness for this state
} state_anim_map_t;

// Get animation mapping for a state
const state_anim_map_t* get_state_anim_map(app_state_t state);
