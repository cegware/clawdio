#pragma once

#include <stdint.h>

// =============================================================
// RLE Codec — Run-Length Encoding for RGB565 Sprite Data
// =============================================================
// Format:
//   [uint8_t count] [uint16_t pixel]
//   count 1-255: repeat pixel 'count' times
//
// This is a simple RLE optimized for pixel-art sprites with 
// large flat-color regions. Typical compression ratio: 4:1 to 8:1.
// =============================================================

namespace RLE {

    // Decode RLE-compressed data into an RGB565 pixel buffer
    // Parameters:
    //   src      - Source RLE data (from PROGMEM/flash)
    //   dst      - Destination RGB565 pixel buffer (must be at least pixel_count * 2 bytes)
    //   pixel_count - Expected number of pixels to decode (e.g., 128*128 = 16384)
    // Returns: number of bytes consumed from src
    uint32_t decode(const uint8_t *src, uint16_t *dst, uint32_t pixel_count);

    // Decode RLE data directly into a line buffer and push to SPI
    // This avoids needing a full frame buffer — decodes and streams row by row
    // Parameters:
    //   src        - Source RLE data
    //   width      - Frame width (128)
    //   height     - Frame height (128)
    //   line_buf   - Temporary line buffer (width * 2 bytes minimum)
    //   push_line  - Callback to push one row of pixels
    // Returns: number of bytes consumed from src
    uint32_t decode_streaming(
        const uint8_t *src, 
        uint16_t width, uint16_t height,
        uint16_t *line_buf,
        void (*push_line)(const uint16_t *pixels, uint16_t count)
    );

    // Encode RGB565 pixel data to RLE
    // Parameters:
    //   src         - Source RGB565 pixel data
    //   pixel_count - Number of pixels to encode
    //   dst         - Destination buffer for RLE data
    //   dst_size    - Max size of destination buffer
    // Returns: number of bytes written to dst
    uint32_t encode(const uint16_t *src, uint32_t pixel_count, uint8_t *dst, uint32_t dst_size);

} // namespace RLE
