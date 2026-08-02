#pragma once

#include <stdint.h>

// =============================================================
// GC9A01 Display Driver — Low-level SPI interface
// 240×240 Round LCD
// =============================================================

namespace GC9A01 {

    // Initialize display hardware (SPI, GPIO, send init sequence)
    void init();
    
    // Reset display via RST pin
    void reset();
    
    // Set drawing window (column/row address)
    void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
    
    // Push a block of RGB565 pixels to the current window
    // Data must be in big-endian byte order (MSB first)
    void push_pixels(const uint16_t *data, uint32_t count);
    
    // Push pixels using DMA (non-blocking, use wait_dma() before next transfer)
    void push_pixels_dma(const uint16_t *data, uint32_t count);
    
    // Wait for DMA transfer to complete
    void wait_dma();
    
    // Fill a rectangular region with a single color
    void fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
    
    // Fill entire screen with color
    void fill_screen(uint16_t color);
    
    // Set a single pixel
    void draw_pixel(uint16_t x, uint16_t y, uint16_t color);
    
    // Set backlight brightness (0-255, uses PWM)
    void set_backlight(uint8_t brightness);

} // namespace GC9A01
