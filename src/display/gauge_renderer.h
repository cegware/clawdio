#pragma once

#include <stdint.h>

// =============================================================
// Gauge Renderer — Circular arc for token usage
// =============================================================

namespace GaugeRenderer {

    // Dynamic Gauge Modes
    typedef enum : uint8_t {
        GAUGE_MODE_NORMAL = 0,    // Standard fill percentage
        GAUGE_MODE_LOADING,       // Spinning arc (Boot/Connecting)
        GAUGE_MODE_RADAR,         // Radar sweep (Reading)
        GAUGE_MODE_PULSE_BLUE,    // Pulsing deep blue (Thinking)
        GAUGE_MODE_PULSE_GREEN,   // Quick green flash (Done)
        GAUGE_MODE_OFF,           // Hidden (Sleep)
        GAUGE_MODE_CYBERPUNK,     // Cyberpunk mode
        GAUGE_MODE_BREATHING      // Gentle pulse for IDLE
    } gauge_mode_t;

    // Initialize gauge renderer (pre-compute lookup tables)
    void init();

    // Set dynamic gauge mode
    void set_mode(gauge_mode_t mode);

    // Call periodically to animate dynamic modes. Returns true if redraw needed.
    bool tick();

    // Render the gauge arc directly to the display
    // Parameters:
    //   percentage  - Fill level (0.0 to 1.0)
    //   prev_pct    - Previous percentage (to optimize partial redraws)
    void render(float percentage, float prev_pct = -1.0f);

    // Render full gauge (background + fill)
    void render_full(float percentage);

    // Get gauge color for a given percentage
    uint16_t get_color(float percentage);

} // namespace GaugeRenderer
