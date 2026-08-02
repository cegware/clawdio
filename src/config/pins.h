#pragma once

// =============================================================
// GPIO Pin Definitions — ESP32 Super Mini → GC9A01 240×240
// =============================================================

// SPI Bus (VSPI)
#define PIN_SPI_SCK      4    // SPI Clock
#define PIN_SPI_MOSI     5    // SPI Data (MOSI)
#define PIN_SPI_MISO    -1    // Not used (display is write-only)

// Display Control
#define PIN_TFT_CS       6    // Chip Select
#define PIN_TFT_DC       7    // Data/Command
#define PIN_TFT_RST     10    // Reset
#define PIN_TFT_BL      -1    // Not used (always on via VDD)

// SPI Speed
#define SPI_FREQUENCY    40000000  // 40 MHz — GC9A01 max

// Future: Button input
// #define PIN_BUTTON      0    // Boot button on ESP32 Super Mini
