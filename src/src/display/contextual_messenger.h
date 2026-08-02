#pragma once

#include "../state/app_state.h"

namespace ContextualMessenger {

    // Initialize the messenger
    void init();

    // Must be called when the application state changes
    void on_state_change(app_state_t new_state);

    // Should be called periodically (e.g. every 500ms) to rotate messages
    void tick();

} // namespace ContextualMessenger
