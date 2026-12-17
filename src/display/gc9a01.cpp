#include "gc9a01.h"
#include "../config/pins.h"
#include "../config/config.h"
#include "../utils/debug.h"

#include <SPI.h>
#include <Arduino.h>

// =============================================================
// GC9A01 Display Driver Implementation
// =============================================================

// SPI instance
static SPIClass *_spi = nullptr;

// DMA buffer (for async transfers)
static volatile bool _dma_busy = false;

// --- Low-level helpers ---

static inline void _dc_command() { digitalWrite(PIN_TFT_DC, LOW); }
static inline void _dc_data()    { digitalWrite(PIN_TFT_DC, HIGH); }
static inline void _cs_low()     { digitalWrite(PIN_TFT_CS, LOW); }
static inline void _cs_high()    { digitalWrite(PIN_TFT_CS, HIGH); }

static void _write_command(uint8_t cmd) {
    _cs_low();
    _dc_command();
    _spi->transfer(cmd);
    _cs_high();
}

static void _write_data(uint8_t data) {
    _cs_low();
    _dc_data();
    _spi->transfer(data);
    _cs_high();
}

static void _write_command_data(uint8_t cmd, const uint8_t *data, uint8_t len) {
    _cs_low();
    _dc_command();
    _spi->transfer(cmd);
    _dc_data();
    for (uint8_t i = 0; i < len; i++) {
        _spi->transfer(data[i]);
    }
    _cs_high();
}

// --- GC9A01 Init Sequence ---
// Based on manufacturer datasheet and common init sequences

static const uint8_t gc9a01_init_cmds[] = {
    // Format: command, num_args, args..., delay_flag (0x80 bit in num_args = 120ms delay after)
    
    0xEF, 0,                         // Inter Register Enable 2
    0xEB, 1, 0x14,
    0xFE, 0,                         // Inter Register Enable 1
    0xEF, 0,                         // Inter Register Enable 2
    0xEB, 1, 0x14,
    0x84, 1, 0x40,
    0x85, 1, 0xFF,
    0x86, 1, 0xFF,
    0x87, 1, 0xFF,
    0x88, 1, 0x0A,
    0x89, 1, 0x21,
    0x8A, 1, 0x00,
    0x8B, 1, 0x80,
    0x8C, 1, 0x01,
    0x8D, 1, 0x01,
    0x8E, 1, 0xFF,
    0x8F, 1, 0xFF,
    0xB6, 2, 0x00, 0x00,             // Display Function Control
    0x36, 1, DISPLAY_MADCTL,          // Memory Access Control (Orientation/Color)
    0x3A, 1, 0x05,                    // Pixel Format: 16-bit RGB565
    0x90, 4, 0x08, 0x08, 0x08, 0x08,
    0xBD, 1, 0x06,
    0xBC, 1, 0x00,
    0xFF, 3, 0x60, 0x01, 0x04,
    0xC3, 1, 0x13,                    // Voltage regulator 1a
    0xC4, 1, 0x13,                    // Voltage regulator 1b
    0xC9, 1, 0x22,                    // Voltage regulator 2a
    0xBE, 1, 0x11,
    0xE1, 2, 0x10, 0x0E,
    0xDF, 3, 0x21, 0x0C, 0x02,
    0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,  // Gamma 1
    0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,  // Gamma 2
    0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,  // Gamma 3
    0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,  // Gamma 4
    0xED, 2, 0x1B, 0x0B,
    0xAE, 1, 0x77,
    0xCD, 1, 0x63,
    0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
    0xE8, 1, 0x34,
    0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70,
                0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
    0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70,
                0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
    0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
    0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
    0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
    0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
    0x98, 2, 0x3E, 0x07,
    0x35, 0,                          // Tearing Effect Line ON
    0x21, 0,                          // Display Inversion ON
    0xFF  // End marker
};

static void _send_init_sequence() {
    const uint8_t *ptr = gc9a01_init_cmds;
    
    while (*ptr != 0xFF || *(ptr + 1) != 0) {
        uint8_t cmd = *ptr++;
        
        if (cmd == 0xFF && *ptr == 0) break;  // End marker
        
        uint8_t num_args = *ptr++;
        bool has_delay = (num_args & 0x80) != 0;
        num_args &= 0x7F;
        
        _cs_low();
        _dc_command();
        _spi->transfer(cmd);
        
        if (num_args > 0) {
            _dc_data();
            for (uint8_t i = 0; i < num_args; i++) {
                _spi->transfer(*ptr++);
            }
        }
        _cs_high();
        
        if (has_delay) delay(120);
    }
}

// --- Public API ---

void GC9A01::init() {
    LOG_DISP("Initializing GC9A01 display...");
    
    // Configure GPIO
    pinMode(PIN_TFT_CS,  OUTPUT);
    pinMode(PIN_TFT_DC,  OUTPUT);
    pinMode(PIN_TFT_RST, OUTPUT);
    if (PIN_TFT_BL >= 0) pinMode(PIN_TFT_BL,  OUTPUT);
    
    _cs_high();
    
    // Setup PWM for backlight
    if (PIN_TFT_BL >= 0) {
        // Arduino-ESP32 3.x LEDC API: channels are assigned per pin
        ledcAttachChannel(PIN_TFT_BL, BL_PWM_FREQ, BL_PWM_RESOLUTION, BL_PWM_CHANNEL);
        ledcWrite(PIN_TFT_BL, 0);  // Start with backlight off
    }
    
    // Initialize SPI (FSPI is the general-purpose SPI host on ESP32-C3)
    _spi = new SPIClass(FSPI);
    _spi->begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_TFT_CS);
    _spi->setFrequency(SPI_FREQUENCY);
    _spi->setDataMode(SPI_MODE0);
    _spi->setBitOrder(MSBFIRST);
    
    // Hardware reset
    reset();
    
    // Send init sequence
    _send_init_sequence();
    
    // Sleep out
    _write_command(0x11);  // Sleep Out
    delay(120);
    
    // Display ON
    _write_command(0x29);  // Display ON
    delay(20);
    
    // Clear screen to black
    fill_screen(COLOR_BLACK);
    
    // Turn on backlight
    set_backlight(BL_BRIGHTNESS_FULL);
    
    LOG_DISP("GC9A01 initialized OK");
}

void GC9A01::reset() {
    digitalWrite(PIN_TFT_RST, HIGH);
    delay(10);
    digitalWrite(PIN_TFT_RST, LOW);
    delay(10);
    digitalWrite(PIN_TFT_RST, HIGH);
    delay(120);
}

void GC9A01::set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t col_data[] = { 
        (uint8_t)(x0 >> 8), (uint8_t)(x0 & 0xFF),
        (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF)
    };
    uint8_t row_data[] = {
        (uint8_t)(y0 >> 8), (uint8_t)(y0 & 0xFF),
        (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF)
    };
    
    _write_command_data(0x2A, col_data, 4);  // Column Address Set
    _write_command_data(0x2B, row_data, 4);  // Row Address Set
    _write_command(0x2C);                     // Memory Write
}

void GC9A01::push_pixels(const uint16_t *data, uint32_t count) {
    _cs_low();
    _dc_data();
    
    // Send pixels in 16-bit big-endian format
    for (uint32_t i = 0; i < count; i++) {
        uint16_t pixel = data[i];
        _spi->transfer16(pixel);
    }
    
    _cs_high();
}

void GC9A01::push_pixels_dma(const uint16_t *data, uint32_t count) {
    // For now, use blocking SPI. ESP32-S2 DMA can be added later
    // by using spi_device_queue_trans()
    // NOTE: must go through transfer16() like push_pixels() — transferBytes()
    // sends the buffer's native little-endian byte order, which swaps the
    // high/low byte of every RGB565 pixel and corrupts colors.
    _cs_low();
    _dc_data();

    for (uint32_t i = 0; i < count; i++) {
        _spi->transfer16(data[i]);
    }

    _cs_high();
}

void GC9A01::wait_dma() {
    // Placeholder — blocking mode doesn't need waiting
}

void GC9A01::fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
    if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
    
    set_window(x, y, x + w - 1, y + h - 1);
    
    uint32_t total = (uint32_t)w * h;
    
    _cs_low();
    _dc_data();
    
    // Send in chunks for efficiency
    for (uint32_t i = 0; i < total; i++) {
        _spi->transfer16(color);
    }
    
    _cs_high();
}

void GC9A01::fill_screen(uint16_t color) {
    fill_rect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, color);
}

void GC9A01::draw_pixel(uint16_t x, uint16_t y, uint16_t color) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    set_window(x, y, x, y);
    
    _cs_low();
    _dc_data();
    _spi->transfer16(color);
    _cs_high();
}

void GC9A01::set_backlight(uint8_t brightness) {
    if (PIN_TFT_BL >= 0) {
        ledcWrite(PIN_TFT_BL, brightness);
    }
}
