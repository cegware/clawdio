#pragma once

#include <stdint.h>
#include <Arduino.h>  // For PROGMEM

// =============================================================
// Icons — WiFi status bitmaps (12×12 pixel, 1-bit)
// =============================================================

// WiFi Connected icon (3 bars + dot)
static const uint8_t ICON_WIFI_ON[] PROGMEM = {
    // 12 columns × 12 rows, packed as column bytes
    0b00000000, 0b00000000,  // Row 0-1
    0b00000000, 0b00011110,  // Row 2-3 (outer arc)
    0b00111111, 0b01100000,  // Row 4-5
    0b01000000, 0b00001111,  // Row 6-7 (middle arc)
    0b00011000, 0b00100000,  // Row 8-9
    0b00000000, 0b00000110,  // Row 10-11 (dot)
};

// WiFi Disconnected icon (X pattern)
static const uint8_t ICON_WIFI_OFF[] PROGMEM = {
    0b10000001,
    0b01000010,
    0b00100100,
    0b00011000,
    0b00011000,
    0b00100100,
    0b01000010,
    0b10000001,
};

// Simplified WiFi icons as 12×12 pixel bitmaps (each row is 2 bytes = 16 bits, using 12)
// We store as simple arrays to draw pixel-by-pixel

namespace Icons {

    // Draw WiFi icon at position
    // status: 0 = disconnected (red X), 1 = connecting (yellow), 2 = connected (green)
    void draw_wifi(int16_t x, int16_t y, uint8_t status);

} // namespace Icons
