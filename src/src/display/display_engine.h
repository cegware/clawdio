#pragma once

#include <stdint.h>
#include "../state/app_state.h"

// =============================================================
// Display Engine — Dirty-region compositor
// =============================================================

// Dirty layer flags
typedef enum : uint8_t {
    LAYER_BACKGROUND  = 0,    // Full-screen background (boot only)
    LAYER_GAUGE       = 1,    // Token gauge arc
    LAYER_MASCOT      = 2,    // Mascot sprite (128×128)
    LAYER_PERCENTAGE  = 3,    // Token percentage text
    LAYER_TIMER       = 4,    // Reset timer text
    LAYER_WIFI_ICON   = 5,    // WiFi status icon
    LAYER_NOTIFICATION = 6,   // Bottom notification text
    LAYER_WEEKLY_BADGE = 7,   // Secondary 7-day usage readout (always visible)

    LAYER_COUNT
} display_layer_t;

namespace DisplayEngine {

    // Initialize the display engine and allocate buffers
    void init();
    
    // Play the boot signature animation
    void play_boot_animation();

    // Mark a layer as needing redraw
    void mark_dirty(display_layer_t layer);

    // Render all dirty layers to the display
    // Called from the Display Task each frame
    void render();

    // Force redraw of all layers
    void redraw_all();

    // Update internal animations (e.g. dynamic gauge). 
    // Called from the Display Task before render.
    void update();

    // Set the gauge dynamic mode
    void set_gauge_mode(uint8_t mode); // Using uint8_t to avoid circular inclusion of gauge_renderer.h

    // Update sprite buffer with new frame data
    // Called from Animation Task when frame changes
    void update_sprite(const uint16_t *frame_data);

    // Single source of truth for what the gauge/percentage/timer/weekly
    // badge show. The 5h session data is always the primary gauge/number/
    // timer; the 7d weekly percentage is always the small secondary badge.
    // Neither ever toggles or swaps — callers just feed raw telemetry here.
    void update_tokens(const token_data_t &tokens);

    // Low-level setters below — used internally by update_tokens(), and
    // for pushing values that aren't tied to session/weekly token data
    // (e.g. the "0%" placeholder shown before the first API response).

    // Update gauge value (0.0 - 1.0)
    void update_gauge(float percentage);

    // Update percentage text
    void update_percentage_text(const char* text);

    // Update timer text (e.g., "4h 12m")
    void update_timer_text(const char *text);

    // Update WiFi status icon
    void update_wifi_icon(uint8_t status);  // 0=off, 1=connecting, 2=connected

    // Update notification text
    void update_notification(const char *text);

    // Set Focus Mode (hides gauge/text, centers mascot, shows large status text)
    void set_focus_mode(bool enable, const char* status_text = "");

    // Show/hide the percentage/"Used" text block only (gauge ring and mascot
    // stay put) — used while an activity (thinking/reading/working/compiling)
    // is animating so the number doesn't visually compete with it.
    void set_usage_visible(bool visible);

    // Set display brightness (for sleep/wake transitions)
    void set_brightness(uint8_t brightness);

} // namespace DisplayEngine
