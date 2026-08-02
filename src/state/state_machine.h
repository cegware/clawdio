#pragma once

#include "app_state.h"

// =============================================================
// State Machine — Transition logic
// =============================================================

namespace StateMachine {

    // Initialize state machine
    void init();

    // Evaluate state transitions based on current app data
    // Returns true if state changed
    bool evaluate();

    // Force a state transition (bypasses normal logic)
    void force_state(app_state_t new_state);

    // Get current state
    app_state_t get_state();

    // Get state name string (for debug logging)
    const char* state_name(app_state_t state);

    // Get activity from string (API response parsing)
    activity_t parse_activity(const char *str);

    // Get a state from its API debug key (e.g. "sleeping", "low_tokens"),
    // or STATE_COUNT if the string doesn't match any known state.
    app_state_t parse_state_key(const char *str);

    // The CLI control panel's "show me any expression on demand" mode.
    // Freezes evaluate() (no automatic transitions) and always shows just
    // the mascot (gauge/%/timer hidden), regardless of which state this is —
    // including re-forcing the state already on screen, unlike force_state()
    // above, which no-ops if there's nothing to transition.
    void enter_debug_state(app_state_t state);

    // Leaves debug mode and immediately re-applies the current state's
    // normal chrome, instead of waiting for the next real transition.
    void exit_debug_override();

    bool is_debug_override();

} // namespace StateMachine
