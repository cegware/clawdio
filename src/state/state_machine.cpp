#include "state_machine.h"
#include "app_state.h"
#include "../animation/anim_engine.h"
#include "../display/display_engine.h"
#include "../display/contextual_messenger.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <Arduino.h>
#include <string.h>

// =============================================================
// State Machine Implementation
// =============================================================

static app_state_t _current_state = STATE_BOOT;
static uint32_t    _state_enter_ms = 0;
static uint32_t    _idle_counter_ms = 0;
static bool        _escalation_fired = false;
static bool        _debug_override = false;
static uint8_t     _consecutive_errors = 0;
static bool        _woke_up_recently = false;

// --- State name strings ---
static const char* _state_names[] = {
    "BOOT", "WIFI_SETUP", "CONNECTING_WIFI", "APP_WIFI_FAILED", "IDLE",
    "THINKING", "READING", "WORKING", "COMPILING",
    "ANSWER_FINISHED", "LOW_TOKENS", "SAD", "ENDING",
    "OVERLOADED", "ERROR", "RATE_LIMITED", "LOGIN_REQUIRED", "SLEEPING", "YAWNING",
    "CELEBRATION", "HAPPY", "LOVE", "COOL"
};

// --- Focus/gauge chrome for a given state ---
// Factored out of _apply_state() so set_debug_override(false) can re-apply
// the current state's normal chrome immediately on unlock, instead of
// waiting for the next real transition to happen to call it.
static void _apply_display_chrome(app_state_t new_state) {
    // Apply Focus Mode and Gauge Mode for specific states
    if (new_state == STATE_CONNECTING_WIFI || new_state == STATE_BOOT) {
        DisplayEngine::set_focus_mode(true, new_state == STATE_BOOT ? L("INICIANDO...", "BOOTING...") : L("CONECTANDO...", "CONNECTING..."));
        DisplayEngine::set_gauge_mode(1); // GAUGE_MODE_LOADING
    } else if (new_state == STATE_WIFI_SETUP) {
        DisplayEngine::set_focus_mode(true, L("CONFIGURAR WIFI", "SETUP WIFI"));
        DisplayEngine::set_gauge_mode(1); // GAUGE_MODE_LOADING
    } else if (new_state == STATE_WIFI_FAILED) {
        DisplayEngine::set_focus_mode(true, L("OFFLINE", "OFFLINE")); // identical in both languages
        DisplayEngine::set_gauge_mode(0); // NORMAL
    } else if (new_state == STATE_ERROR) {
        // g_app_data.last_error is a dynamic error-code string (not a
        // translatable literal) — left exactly as-is when present.
        DisplayEngine::set_focus_mode(true, g_app_data.last_error[0] != '\0' ? g_app_data.last_error : L("ERRO DE API", "API ERROR"));
        DisplayEngine::set_gauge_mode(0); // NORMAL
    } else if (new_state == STATE_RATE_LIMITED) {
        DisplayEngine::set_focus_mode(true, L("CALMA AI! (429)", "EASY THERE! (429)"));
        DisplayEngine::set_gauge_mode(0); // NORMAL
    } else if (new_state == STATE_LOGIN_REQUIRED) {
        // "FACA LOGIN" (no cedilla) — the 5x7 bitmap font only covers ASCII
        // 32-126, matching the rest of the codebase's accent-free PT strings.
        DisplayEngine::set_focus_mode(true, L("FACA LOGIN", "LOGIN REQUIRED"));
        DisplayEngine::set_gauge_mode(0); // NORMAL
    } else if (new_state == STATE_SLEEPING || new_state == STATE_YAWNING) {
        DisplayEngine::set_focus_mode(true, new_state == STATE_SLEEPING ? "Zzz..." : "");
        DisplayEngine::set_gauge_mode(5); // GAUGE_MODE_OFF
    } else if (new_state == STATE_CELEBRATION) {
        DisplayEngine::set_focus_mode(true, ""); // Just the mascot
        DisplayEngine::set_gauge_mode(0); // NORMAL
    } else {
        DisplayEngine::set_focus_mode(false, "");

        // Percentage/"Used" text competes visually with the mascot + gauge
        // during activities, so hide it for those and restore it otherwise.
        bool is_activity = (new_state == STATE_THINKING || new_state == STATE_READING ||
                             new_state == STATE_WORKING || new_state == STATE_COMPILING);
        DisplayEngine::set_usage_visible(!is_activity);

        // Gauge dynamic colors for activities
        if (new_state == STATE_THINKING) {
            DisplayEngine::set_gauge_mode(3); // GAUGE_MODE_PULSE_BLUE
        } else if (new_state == STATE_READING) {
            DisplayEngine::set_gauge_mode(2); // GAUGE_MODE_RADAR
        } else if (new_state == STATE_COMPILING) {
            DisplayEngine::set_gauge_mode(1); // GAUGE_MODE_LOADING (spinner fits "building")
        } else if (new_state == STATE_ANSWER_FINISHED) {
            DisplayEngine::set_gauge_mode(4); // GAUGE_MODE_PULSE_GREEN
        } else if (new_state == STATE_COOL) {
            DisplayEngine::set_gauge_mode(6); // GAUGE_MODE_CYBERPUNK
        } else if (new_state == STATE_IDLE) {
            DisplayEngine::set_gauge_mode(7); // GAUGE_MODE_BREATHING
        } else {
            DisplayEngine::set_gauge_mode(0); // GAUGE_MODE_NORMAL
        }
    }

    // The CLI's "show me any expression on demand" mode: whatever state was
    // forced, always show just the mascot — overrides everything above.
    if (_debug_override) {
        DisplayEngine::set_focus_mode(true, "");
        DisplayEngine::set_gauge_mode(0);
    }
}

// --- Apply state change ---
static void _apply_state(app_state_t new_state) {
    if (new_state == _current_state) return;

    app_state_t old_state = _current_state;
    _current_state = new_state;
    _state_enter_ms = millis();
    _escalation_fired = false;

    // Tracks repeated failures so the mascot can get visibly fed up (see the
    // ANIM_ANGRY override below) instead of showing the same calm ERROR/
    // OVERLOADED loop no matter how many times in a row things go wrong.
    if (new_state == STATE_ERROR || new_state == STATE_RATE_LIMITED || new_state == STATE_LOGIN_REQUIRED) {
        _consecutive_errors++;
    } else if (new_state == STATE_IDLE || new_state == STATE_ANSWER_FINISHED) {
        _consecutive_errors = 0;
    }

    // A real wake-up (not a false alarm) — consumed by STATE_IDLE below to
    // fire ANIM_LOVE on the first activity after sleeping, same idea as
    // first_message_today but for "welcome back" instead of "good morning".
    if (old_state == STATE_YAWNING && new_state == STATE_IDLE) {
        _woke_up_recently = true;
    }

    g_app_data.previous_state = old_state;
    g_app_data.current_state = new_state;

    LOG_STATE("Transition: %s -> %s",
              StateMachine::state_name(old_state),
              StateMachine::state_name(new_state));

    // Notify messenger
    ContextualMessenger::on_state_change(new_state);

    _apply_display_chrome(new_state);

    // Look up animation mapping
    const state_anim_map_t *map = get_state_anim_map(new_state);
    if (map) {
        // Repeated ERROR/RATE_LIMITED without a clean resolution in between
        // escalates to ANIM_ANGRY instead of the state's normal calm loop —
        // ANIM_ANGRY was fully defined (registry entry + generated sprite)
        // but never wired to anything, so it never actually played.
        bool angry = (new_state == STATE_ERROR || new_state == STATE_RATE_LIMITED || new_state == STATE_LOGIN_REQUIRED) &&
                     _consecutive_errors >= ERROR_ANGER_THRESHOLD;
        anim_id_t base_anim = angry ? ANIM_ANGRY : map->primary_anim;

        // Set base animation
        AnimEngine::set_base_anim(base_anim);

        if (angry) {
            AnimEngine::play(ANIM_ANGRY, true);
        }
        // Custom enter animation logic for YAWNING (waking up)
        else if (old_state == STATE_SLEEPING && new_state == STATE_YAWNING) {
            AnimEngine::play(ANIM_YAWNING, true);
            AnimEngine::queue(ANIM_SURPRISED);
        }
        // Custom enter animation for YAWNING (falling asleep)
        else if (new_state == STATE_YAWNING) {
            AnimEngine::play(ANIM_YAWNING, true);
        }
        // Enter animations from Pilar 4a
        else if (old_state == STATE_IDLE && (new_state == STATE_THINKING || new_state == STATE_WORKING || new_state == STATE_LOW_TOKENS)) {
            AnimEngine::play(ANIM_SURPRISED, true);
        }
        else if (old_state == STATE_ERROR && new_state == STATE_IDLE) {
            AnimEngine::play(ANIM_HAPPY, true);
        }
        // Play enter animation if defined
        else if (map->enter_anim != ANIM_NONE) {
            AnimEngine::play(map->enter_anim, true);
        } else {
            AnimEngine::play(map->primary_anim, true);
        }

        // Update backlight
        DisplayEngine::set_brightness(map->backlight);
    }
}

// --- Public API ---

void StateMachine::init() {
    _current_state = STATE_BOOT;
    _state_enter_ms = millis();
    _idle_counter_ms = 0;
    
    LOG_STATE("State Machine initialized");
}

bool StateMachine::evaluate() {
    if (_debug_override) return false;

    uint32_t now = millis();
    uint32_t in_state_ms = now - _state_enter_ms;
    app_state_t next = _current_state;
    
    // Access shared app data
    wifi_status_t wifi = g_app_data.wifi_status;
    activity_t    activity = g_app_data.activity;
    uint8_t       session_pct = g_app_data.tokens.session_pct;
    uint8_t       warning_pct  = g_app_data.tokens.warning_pct;
    uint8_t       low_pct      = g_app_data.tokens.low_pct;
    uint8_t       critical_pct = g_app_data.tokens.critical_pct;
    
    switch (_current_state) {
        
        // --- BOOT ---
        case STATE_BOOT:
            if (wifi == APP_WIFI_NEEDS_SETUP) {
                next = STATE_WIFI_SETUP;
            } else {
                next = STATE_CONNECTING_WIFI;
            }
            break;
            
        // --- WIFI_SETUP ---
        case STATE_WIFI_SETUP:
            if (wifi == APP_WIFI_CONNECTING) {
                next = STATE_CONNECTING_WIFI;
            }
            break;
        
        // --- CONNECTING_WIFI ---
        case STATE_CONNECTING_WIFI:
            if (wifi == APP_WIFI_CONNECTED) {
                next = STATE_IDLE;
            } else if (wifi == APP_WIFI_FAILED && in_state_ms > WIFI_RETRY_DELAY_MS) {
                next = STATE_WIFI_FAILED;
            } else if (wifi == APP_WIFI_NEEDS_SETUP) {
                next = STATE_WIFI_SETUP;
            }
            break;
        
        // --- APP_WIFI_FAILED ---
        case STATE_WIFI_FAILED:
            if (wifi == APP_WIFI_CONNECTED) {
                next = STATE_IDLE;
            } else if (wifi == APP_WIFI_CONNECTING) {
                next = STATE_CONNECTING_WIFI;
            }
            break;
        
        // --- IDLE ---
        case STATE_IDLE:
            // Check for special events first
            if (g_app_data.weekly_reset) {
                g_app_data.weekly_reset = false;
                next = STATE_CELEBRATION;
                break;
            }
            if (g_app_data.first_message_today && activity != ACTIVITY_IDLE) {
                g_app_data.first_message_today = false;
                next = STATE_LOVE;
                break;
            }
            if (_woke_up_recently && activity != ACTIVITY_IDLE) {
                _woke_up_recently = false;
                next = STATE_LOVE;
                break;
            }

            // Micro-interactions (look around, blink)
            // LOGIC_TICK_MS = 500ms. 5% chance = ~1 every 10 seconds.
            if (in_state_ms > 3000 && (esp_random() % 20) == 0) {
                uint32_t r = esp_random() % 3;
                if (r == 0) AnimEngine::play(ANIM_LOOK_LEFT, true);
                else if (r == 1) AnimEngine::play(ANIM_LOOK_RIGHT, true);
                else AnimEngine::play(ANIM_BLINK, true);
            }
            
            // Activity-based transitions
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
            if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
            if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR;    break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }

            // Token-based transitions (session_pct is usage %, so higher is worse)
            if (session_pct >= critical_pct) { next = STATE_ENDING; break; }
            if (session_pct >= low_pct)      { next = STATE_SAD; break; }
            if (session_pct >= warning_pct)  { next = STATE_LOW_TOKENS; break; }
            
            // Idle timeout → sleeping
            _idle_counter_ms += LOGIC_TICK_MS;
            if (_idle_counter_ms >= IDLE_TIMEOUT_MS) {
                next = STATE_YAWNING;
                _idle_counter_ms = 0;
            }
            
            // Random cool trigger when tokens are abundant (e.g. <= 5%)
            // 1 in 1200 chance every 500ms = ~1 every 10 minutes.
            if (session_pct <= TOKEN_GREAT_PCT && (esp_random() % 1200) == 0) {
                next = STATE_COOL;
            }
            break;
        
        // --- THINKING ---
        case STATE_THINKING:
            if (!_escalation_fired && in_state_ms > STATE_ESCALATION_MS) {
                AnimEngine::play(ANIM_CURIOUS, true);
                _escalation_fired = true;
            }
            if (in_state_ms > 1500) {
                if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
                if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
                if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
            }
            if (activity == ACTIVITY_DONE)     { next = STATE_ANSWER_FINISHED; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR; break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            if (activity == ACTIVITY_IDLE && in_state_ms > 3000) { next = STATE_IDLE; break; }
            break;

        // --- READING ---
        case STATE_READING:
            if (in_state_ms > 1500) {
                if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
                if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            }
            if (activity == ACTIVITY_DONE)     { next = STATE_ANSWER_FINISHED; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR; break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            if (activity == ACTIVITY_IDLE && in_state_ms > 2000) { next = STATE_IDLE; break; }
            break;

        // --- WORKING ---
        case STATE_WORKING:
            if (in_state_ms > 1500) {
                if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
                if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
                if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            }
            if (activity == ACTIVITY_DONE)     { next = STATE_ANSWER_FINISHED; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR; break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            if (activity == ACTIVITY_IDLE && in_state_ms > 2000) { next = STATE_IDLE; break; }
            break;

        // --- COMPILING ---
        case STATE_COMPILING:
            if (!_escalation_fired && in_state_ms > STATE_ESCALATION_MS) {
                AnimEngine::play(ANIM_LOOK_LEFT, true);
                _escalation_fired = true;
            }
            if (in_state_ms > 1500) {
                if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
                if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING; break; }
            }
            if (activity == ACTIVITY_DONE)  { next = STATE_ANSWER_FINISHED; break; }
            if (activity == ACTIVITY_ERROR) { next = STATE_ERROR; break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            if (activity == ACTIVITY_IDLE && in_state_ms > 3000) { next = STATE_IDLE; break; }
            break;

        // --- ANSWER_FINISHED ---
        case STATE_ANSWER_FINISHED:
            if (in_state_ms > 3000) { next = STATE_IDLE; }
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; }
            break;
        
        // --- LOW_TOKENS ---
        case STATE_LOW_TOKENS:
            if (session_pct < warning_pct) { next = STATE_IDLE; break; }
            if (session_pct >= low_pct) { next = STATE_SAD; break; }
            // Low tokens is a warning overlay, not a lockout — keep reflecting
            // Claude's real activity exactly like STATE_IDLE does, instead of
            // freezing on the low-token face while work keeps happening.
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
            if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
            if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR;    break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            break;

        // --- SAD ---
        case STATE_SAD:
            if (session_pct < low_pct) { next = STATE_LOW_TOKENS; break; }
            if (session_pct >= critical_pct) { next = STATE_ENDING; break; }
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
            if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
            if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR;    break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            break;

        // --- ENDING ---
        case STATE_ENDING:
            if (session_pct < critical_pct) { next = STATE_SAD; break; }
            if (session_pct >= 100) { next = STATE_OVERLOADED; break; }
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; break; }
            if (activity == ACTIVITY_READING)  { next = STATE_READING;  break; }
            if (activity == ACTIVITY_WRITING)  { next = STATE_WORKING;  break; }
            if (activity == ACTIVITY_BUILDING) { next = STATE_COMPILING; break; }
            if (activity == ACTIVITY_ERROR)    { next = STATE_ERROR;    break; }
            if (activity == ACTIVITY_RATE_LIMIT) { next = STATE_RATE_LIMITED; break; }
            if (activity == ACTIVITY_LOGIN_REQUIRED) { next = STATE_LOGIN_REQUIRED; break; }
            break;
        
        // --- OVERLOADED ---
        case STATE_OVERLOADED:
            if (session_pct < 50) { next = STATE_CELEBRATION; }  // Token reset!
            break;
        
        // --- ERROR ---
        case STATE_ERROR:
            if (activity != ACTIVITY_ERROR && in_state_ms > 5000) { next = STATE_IDLE; }
            break;
            
        // --- RATE_LIMITED ---
        case STATE_RATE_LIMITED:
            if (activity != ACTIVITY_RATE_LIMIT && in_state_ms > 5000) { next = STATE_IDLE; }
            break;

        // --- LOGIN_REQUIRED ---
        case STATE_LOGIN_REQUIRED:
            if (activity != ACTIVITY_LOGIN_REQUIRED && in_state_ms > 5000) { next = STATE_IDLE; }
            break;

        // --- SLEEPING ---
        case STATE_SLEEPING:
            if (activity != ACTIVITY_IDLE) { next = STATE_YAWNING; }
            if (wifi == APP_WIFI_FAILED) { next = STATE_WIFI_FAILED; }
            
            // Deep sleep text after 10 minutes (600000 ms)
            if (in_state_ms > 600000) {
                DisplayEngine::set_focus_mode(true, "...");
            }
            break;
        
        // --- YAWNING ---
        case STATE_YAWNING:
            // Yawn animation plays once, then transitions
            if (in_state_ms > YAWN_DURATION_MS) {
                if (activity != ACTIVITY_IDLE) {
                    next = STATE_IDLE;  // Wake up!
                } else {
                    next = STATE_SLEEPING;
                }
            }
            break;
        
        // --- CELEBRATION ---
        case STATE_CELEBRATION:
            if (in_state_ms > 5000) { next = STATE_HAPPY; }
            break;
        
        // --- HAPPY ---
        case STATE_HAPPY:
            if (in_state_ms > 5000) {
                // Coming from a weekly token reset is worth a guaranteed
                // victory lap instead of leaving ANIM_COOL to a 1-in-1200
                // dice roll that only fires while idle with tokens to spare.
                next = (g_app_data.previous_state == STATE_CELEBRATION) ? STATE_COOL : STATE_IDLE;
            }
            if (activity == ACTIVITY_THINKING) { next = STATE_THINKING; }
            break;
        
        // --- LOVE ---
        case STATE_LOVE:
            if (in_state_ms > 3000) { next = STATE_IDLE; }
            break;
        
        // --- COOL ---
        case STATE_COOL:
            if (in_state_ms > 8000) { next = STATE_IDLE; }
            if (activity != ACTIVITY_IDLE) { next = STATE_IDLE; }
            break;
        
        default:
            next = STATE_IDLE;
            break;
    }
    
    // Reset idle counter when not idle
    if (_current_state != STATE_IDLE) {
        _idle_counter_ms = 0;
    }
    
    // Apply transition if state changed
    if (next != _current_state) {
        _apply_state(next);
        return true;
    }
    
    return false;
}

void StateMachine::force_state(app_state_t new_state) {
    _apply_state(new_state);
}

app_state_t StateMachine::get_state() {
    return _current_state;
}

const char* StateMachine::state_name(app_state_t state) {
    if (state < STATE_COUNT) return _state_names[state];
    return "UNKNOWN";
}

activity_t StateMachine::parse_activity(const char *str) {
    if (strcmp(str, "idle") == 0)      return ACTIVITY_IDLE;
    if (strcmp(str, "thinking") == 0)  return ACTIVITY_THINKING;
    if (strcmp(str, "reading") == 0)   return ACTIVITY_READING;
    if (strcmp(str, "writing") == 0)   return ACTIVITY_WRITING;
    if (strcmp(str, "building") == 0)  return ACTIVITY_BUILDING;
    if (strcmp(str, "error") == 0)     return ACTIVITY_ERROR;
    if (strcmp(str, "done") == 0)      return ACTIVITY_DONE;
    if (strcmp(str, "login_required") == 0) return ACTIVITY_LOGIN_REQUIRED;
    return ACTIVITY_UNKNOWN;
}

app_state_t StateMachine::parse_state_key(const char *str) {
    if (strcmp(str, "boot") == 0)             return STATE_BOOT;
    if (strcmp(str, "wifi_setup") == 0)       return STATE_WIFI_SETUP;
    if (strcmp(str, "connecting_wifi") == 0)  return STATE_CONNECTING_WIFI;
    if (strcmp(str, "wifi_failed") == 0)      return STATE_WIFI_FAILED;
    if (strcmp(str, "idle") == 0)             return STATE_IDLE;
    if (strcmp(str, "thinking") == 0)         return STATE_THINKING;
    if (strcmp(str, "reading") == 0)          return STATE_READING;
    if (strcmp(str, "working") == 0)          return STATE_WORKING;
    if (strcmp(str, "compiling") == 0)        return STATE_COMPILING;
    if (strcmp(str, "answer_finished") == 0)  return STATE_ANSWER_FINISHED;
    if (strcmp(str, "low_tokens") == 0)       return STATE_LOW_TOKENS;
    if (strcmp(str, "sad") == 0)              return STATE_SAD;
    if (strcmp(str, "ending") == 0)           return STATE_ENDING;
    if (strcmp(str, "overloaded") == 0)       return STATE_OVERLOADED;
    if (strcmp(str, "error") == 0)            return STATE_ERROR;
    if (strcmp(str, "rate_limited") == 0)     return STATE_RATE_LIMITED;
    if (strcmp(str, "login_required") == 0)   return STATE_LOGIN_REQUIRED;
    if (strcmp(str, "sleeping") == 0)         return STATE_SLEEPING;
    if (strcmp(str, "yawning") == 0)          return STATE_YAWNING;
    if (strcmp(str, "celebration") == 0)      return STATE_CELEBRATION;
    if (strcmp(str, "happy") == 0)            return STATE_HAPPY;
    if (strcmp(str, "love") == 0)             return STATE_LOVE;
    if (strcmp(str, "cool") == 0)             return STATE_COOL;
    return STATE_COUNT;
}

void StateMachine::enter_debug_state(app_state_t state) {
    _debug_override = true;
    force_state(state);
    // force_state()/_apply_state() no-ops if `state` is already current —
    // re-apply chrome unconditionally so re-selecting the on-screen
    // expression still (re)engages the debug "just the mascot" look.
    _apply_display_chrome(_current_state);
}

void StateMachine::exit_debug_override() {
    _debug_override = false;
    _apply_display_chrome(_current_state);
}

bool StateMachine::is_debug_override() {
    return _debug_override;
}
