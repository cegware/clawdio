#pragma once

#include <stdint.h>

// =============================================================
// Text Renderer — Bitmap font (5×7 pixel font)
// =============================================================

namespace TextRenderer {

    // Initialize text renderer
    void init();

    // Draw a string at position (x, y) with given color
    // Text is horizontally centered if center=true
    void draw_string(int16_t x, int16_t y, const char *text, uint16_t color, bool center = false, uint8_t scale = 1);

    // Draw a single character at position (x, y)
    void draw_char(int16_t x, int16_t y, char c, uint16_t color, uint8_t scale = 1);

    // Get pixel width of a string
    uint16_t string_width(const char *text, uint8_t scale = 1);

    // Clear a text region (fill with black)
    void clear_region(int16_t x, int16_t y, uint16_t w, uint16_t h);

} // namespace TextRenderer
