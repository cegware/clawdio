#include "icons.h"
#include "gc9a01.h"
#include "../config/config.h"

// =============================================================
// Icons Implementation
// =============================================================

// WiFi Connected — 12×12 pixel art
static const uint8_t _wifi_connected[12][12] = {
    {0,0,0,1,1,1,1,1,1,0,0,0},
    {0,0,1,0,0,0,0,0,0,1,0,0},
    {0,1,0,0,0,0,0,0,0,0,1,0},
    {1,0,0,0,1,1,1,1,0,0,0,1},
    {0,0,0,1,0,0,0,0,1,0,0,0},
    {0,0,1,0,0,0,0,0,0,1,0,0},
    {0,0,0,0,0,1,1,0,0,0,0,0},
    {0,0,0,0,1,0,0,1,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,1,1,0,0,0,0,0},
    {0,0,0,0,0,1,1,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
};

// WiFi Disconnected — 12×12 X pattern
static const uint8_t _wifi_off[12][12] = {
    {1,1,0,0,0,0,0,0,0,0,1,1},
    {1,1,1,0,0,0,0,0,0,1,1,1},
    {0,1,1,1,0,0,0,0,1,1,1,0},
    {0,0,1,1,1,0,0,1,1,1,0,0},
    {0,0,0,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,1,1,1,1,0,0,0,0},
    {0,0,0,0,1,1,1,1,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,0,0,0},
    {0,0,1,1,1,0,0,1,1,1,0,0},
    {0,1,1,1,0,0,0,0,1,1,1,0},
    {1,1,1,0,0,0,0,0,0,1,1,1},
    {1,1,0,0,0,0,0,0,0,0,1,1},
};

// WiFi Connecting — 12×12 dots pattern
static const uint8_t _wifi_connecting[12][12] = {
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,1,1,0,0,0,0,1,1,0,0},
    {0,0,1,1,0,0,0,0,1,1,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,1,1,0,0,0,0,0},
    {0,0,0,0,0,1,1,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0},
};

void Icons::draw_wifi(int16_t x, int16_t y, uint8_t status) {
    const uint8_t (*icon)[12];
    uint16_t color;
    
    switch (status) {
        case 2:  // Connected
            icon = _wifi_connected;
            color = COLOR_WIFI_OK;
            break;
        case 1:  // Connecting
            icon = _wifi_connecting;
            color = COLOR_WIFI_CONN;
            break;
        default: // Disconnected
            icon = _wifi_off;
            color = COLOR_WIFI_OFF;
            break;
    }
    
    // Draw pixel by pixel (small 12×12 icon, fast enough)
    for (uint8_t row = 0; row < 12; row++) {
        for (uint8_t col = 0; col < 12; col++) {
            uint16_t px_color = icon[row][col] ? color : COLOR_BLACK;
            GC9A01::draw_pixel(x + col, y + row, px_color);
        }
    }
}
