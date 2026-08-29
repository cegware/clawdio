#include "gauge_renderer.h"
#include "gc9a01.h"
#include "../config/config.h"
#include "../utils/math_utils.h"
#include "../utils/debug.h"
#include "../state/app_state.h"

#include <math.h>

// =============================================================
// Gauge Renderer Implementation
// =============================================================

// Pre-computed squared radii
static uint32_t _r_outer_sq;
static uint32_t _r_inner_sq;

// Line buffer for rendering arc segments
static uint16_t _line_buf[SCREEN_WIDTH];

// Dynamic state
static GaugeRenderer::gauge_mode_t _current_mode = GaugeRenderer::GAUGE_MODE_NORMAL;
static uint32_t _anim_ticks = 0;
static uint32_t _last_tick_ms = 0;

void GaugeRenderer::init() {
    _r_outer_sq = (uint32_t)GAUGE_RADIUS_OUTER * GAUGE_RADIUS_OUTER;
    _r_inner_sq = (uint32_t)GAUGE_RADIUS_INNER * GAUGE_RADIUS_INNER;
    
    LOG_DISP("Gauge renderer initialized (r_in=%d, r_out=%d)", 
             GAUGE_RADIUS_INNER, GAUGE_RADIUS_OUTER);
}

uint16_t GaugeRenderer::get_color(float percentage) {
    // Same thresholds as _render_percentage()'s number color and the
    // SAD/LOW_TOKENS state transitions, so arc/number/mascot mood agree.
    if (percentage >= (g_app_data.tokens.low_pct / 100.0f)) return COLOR_GAUGE_RED;
    if (percentage >= (g_app_data.tokens.warning_pct / 100.0f)) return COLOR_GAUGE_YELLOW;
    if (_current_mode == GaugeRenderer::GAUGE_MODE_CYBERPUNK) {
        // Solid cyan for cool state
        return 0x07FF; // Cyan
    }

    return COLOR_GAUGE_GREEN;
}

void GaugeRenderer::set_mode(GaugeRenderer::gauge_mode_t mode) {
    _current_mode = mode;
    _anim_ticks = 0;
}

bool GaugeRenderer::tick() {
    if (_current_mode == GAUGE_MODE_NORMAL || _current_mode == GAUGE_MODE_OFF) return false;
    
    uint32_t now = millis();
    if (now - _last_tick_ms > 30) { // ~33fps animation tick
        _anim_ticks++;
        _last_tick_ms = now;
        return true;
    }
    return false;
}

void GaugeRenderer::render_full(float percentage) {
    if (_current_mode == GAUGE_MODE_OFF) return;

    // Default normal values
    float fill_start = GAUGE_ARC_START_DEG;
    float fill_end = GAUGE_ARC_START_DEG + (GAUGE_ARC_SWEEP_DEG * percentage);
    uint16_t fill_color = get_color(percentage);
    
    // Override for dynamic modes
    if (_current_mode == GAUGE_MODE_LOADING) {
        float offset = fmod(_anim_ticks * 4.0f, GAUGE_ARC_SWEEP_DEG);
        fill_start = GAUGE_ARC_START_DEG + offset;
        fill_end = fill_start + 45.0f; // 45 degree spinner
        fill_color = COLOR_GAUGE_YELLOW;
    } else if (_current_mode == GAUGE_MODE_RADAR) {
        float offset = fmod(_anim_ticks * 8.0f, GAUGE_ARC_SWEEP_DEG);
        fill_start = GAUGE_ARC_START_DEG;
        fill_end = GAUGE_ARC_START_DEG + offset;
        fill_color = COLOR_GAUGE_ORANGE;
    } else if (_current_mode == GAUGE_MODE_PULSE_BLUE) {
        fill_end = GAUGE_ARC_END_DEG; // Full arc
        // Pulse brightness (simple toggling or wave)
        float wave = (sin(_anim_ticks * 0.1f) + 1.0f) * 0.5f;
        uint8_t b = 15 + (uint8_t)(wave * 16.0f); // 15 to 31 in 5-bit blue
        fill_color = b; // Pure blue
    } else if (_current_mode == GAUGE_MODE_PULSE_GREEN) {
        fill_end = GAUGE_ARC_END_DEG; // Full arc
        // Flash and fade
        if (_anim_ticks > 20) fill_end = GAUGE_ARC_START_DEG; // disappear after 600ms
        fill_color = COLOR_GAUGE_GREEN;
    } else if (_current_mode == GAUGE_MODE_BREATHING) {
        float wave = (sin(_anim_ticks * 0.05f) + 1.0f) * 0.5f; // 0.0 to 1.0 slowly
        // Dim the fill_color slightly (scale 50% to 100%)
        uint16_t c = fill_color;
        uint8_t r = (c >> 11) & 0x1F;
        uint8_t g = (c >> 5) & 0x3F;
        uint8_t b = c & 0x1F;
        
        float scale = 0.5f + (wave * 0.5f);
        r = (uint8_t)(r * scale);
        g = (uint8_t)(g * scale);
        b = (uint8_t)(b * scale);
        
        fill_color = (r << 11) | (g << 5) | b;
    }
    
    // Bounding box for the gauge arc (outer ring area)
    // We only need to render the ring area, not the full screen
    int16_t bbox_x0 = GAUGE_CENTER_X - GAUGE_RADIUS_OUTER;
    int16_t bbox_y0 = GAUGE_CENTER_Y - GAUGE_RADIUS_OUTER;
    int16_t bbox_x1 = GAUGE_CENTER_X + GAUGE_RADIUS_OUTER;
    int16_t bbox_y1 = GAUGE_CENTER_Y + GAUGE_RADIUS_OUTER;
    
    // Clamp to screen
    if (bbox_x0 < 0) bbox_x0 = 0;
    if (bbox_y0 < 0) bbox_y0 = 0;
    if (bbox_x1 >= SCREEN_WIDTH)  bbox_x1 = SCREEN_WIDTH - 1;
    if (bbox_y1 >= SCREEN_HEIGHT) bbox_y1 = SCREEN_HEIGHT - 1;
    
    // Render line by line
    bool pixel_valid[SCREEN_WIDTH];
    
    for (int16_t y = bbox_y0; y <= bbox_y1; y++) {
        uint16_t line_width = bbox_x1 - bbox_x0 + 1;
        bool has_arc_pixel = false;
        
        for (int16_t x = bbox_x0; x <= bbox_x1; x++) {
            int32_t dx = x - GAUGE_CENTER_X;
            int32_t dy = y - GAUGE_CENTER_Y;
            uint32_t d2 = dx * dx + dy * dy;
            
            uint16_t idx = x - bbox_x0;
            pixel_valid[idx] = false;
            
            // Check if pixel is in the arc ring
            if (d2 >= _r_inner_sq && d2 <= _r_outer_sq) {
                // Calculate angle (0° = top, clockwise)
                float angle = MathUtils::fast_atan2_deg((float)dx, (float)(-dy));
                
                // Normalize angle for the arc range (225° to 495°)
                while (angle < GAUGE_ARC_START_DEG) angle += 360.0f;
                
                if (angle >= GAUGE_ARC_START_DEG && angle <= GAUGE_ARC_END_DEG) {
                    pixel_valid[idx] = true;
                    has_arc_pixel = true;
                    
                    // Segment logic
                    float rel_angle = angle - GAUGE_ARC_START_DEG;
                    float seg_size = 9.0f; // 8 degree segment, 1 degree gap
                    float gap_size = 2.0f;
                    
                    float mod_angle = fmod(rel_angle, seg_size);
                    
                    if (mod_angle < (seg_size - gap_size)) {
                        // Handle wrap-around for loading spinner
                        bool in_fill = false;
                        if (fill_end > GAUGE_ARC_END_DEG) {
                            float wrapped_end = GAUGE_ARC_START_DEG + (fill_end - GAUGE_ARC_END_DEG);
                            in_fill = (angle >= fill_start && angle <= GAUGE_ARC_END_DEG) || 
                                      (angle >= GAUGE_ARC_START_DEG && angle <= wrapped_end);
                        } else {
                            in_fill = (angle >= fill_start && angle <= fill_end);
                        }
                        
                        if (in_fill) {
                            _line_buf[idx] = fill_color;  // Filled portion
                        } else {
                            _line_buf[idx] = COLOR_GAUGE_BG;  // Background portion
                        }
                    } else {
                        // Gap between segments
                        _line_buf[idx] = COLOR_BLACK;
                    }
                } else {
                    // We must clear the pixels outside the sweep but still inside the ring
                    pixel_valid[idx] = true;
                    _line_buf[idx] = COLOR_BLACK;  // Outside arc sweep
                    has_arc_pixel = true;
                }
            }
        }
        
        // Push contiguous blocks of valid pixels
        if (has_arc_pixel) {
            int16_t start_idx = -1;
            for (uint16_t i = 0; i <= line_width; i++) {
                bool is_valid = (i < line_width) && pixel_valid[i];
                
                if (is_valid && start_idx == -1) {
                    start_idx = i;
                } else if (!is_valid && start_idx != -1) {
                    // Push the segment
                    uint16_t seg_len = i - start_idx;
                    GC9A01::set_window(bbox_x0 + start_idx, y, bbox_x0 + i - 1, y);
                    GC9A01::push_pixels(&_line_buf[start_idx], seg_len);
                    start_idx = -1;
                }
            }
        }
    }
}

void GaugeRenderer::render(float percentage, float prev_pct) {
    if (prev_pct < 0.0f) {
        // Full render
        render_full(percentage);
        return;
    }
    
    // Optimization: only redraw the changed portion of the arc
    // For simplicity in v1, do a full redraw — the arc is only ~20px wide
    // and only redraws when token % changes (~every 5s)
    render_full(percentage);
}
