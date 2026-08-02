#include "rle_codec.h"
#include "../utils/debug.h"

#include <Arduino.h>  // For pgm_read_byte / pgm_read_word

// =============================================================
// RLE Codec Implementation
// =============================================================

uint32_t RLE::decode(const uint8_t *src, uint16_t *dst, uint32_t pixel_count) {
    const uint8_t *start = src;
    uint32_t pixels_written = 0;
    
    while (pixels_written < pixel_count) {
        // Read run count
        uint8_t count = pgm_read_byte(src++);
        
        // Read pixel value (2 bytes, big-endian)
        uint8_t hi = pgm_read_byte(src++);
        uint8_t lo = pgm_read_byte(src++);
        uint16_t pixel = (hi << 8) | lo;
        
        // Clamp count to remaining pixels
        if (pixels_written + count > pixel_count) {
            count = pixel_count - pixels_written;
        }
        
        // Fill run
        for (uint8_t i = 0; i < count; i++) {
            dst[pixels_written++] = pixel;
        }
    }
    
    return (uint32_t)(src - start);
}

uint32_t RLE::decode_streaming(
    const uint8_t *src, 
    uint16_t width, uint16_t height,
    uint16_t *line_buf,
    void (*push_line)(const uint16_t *pixels, uint16_t count)
) {
    const uint8_t *start = src;
    uint32_t total_pixels = (uint32_t)width * height;
    uint32_t pixels_decoded = 0;
    uint16_t line_pos = 0;
    
    while (pixels_decoded < total_pixels) {
        uint8_t count = pgm_read_byte(src++);
        uint8_t hi = pgm_read_byte(src++);
        uint8_t lo = pgm_read_byte(src++);
        uint16_t pixel = (hi << 8) | lo;
        
        for (uint8_t i = 0; i < count && pixels_decoded < total_pixels; i++) {
            line_buf[line_pos++] = pixel;
            pixels_decoded++;
            
            // When we've filled a line, push it
            if (line_pos >= width) {
                push_line(line_buf, width);
                line_pos = 0;
            }
        }
    }
    
    // Push any remaining partial line
    if (line_pos > 0) {
        push_line(line_buf, line_pos);
    }
    
    return (uint32_t)(src - start);
}

uint32_t RLE::encode(const uint16_t *src, uint32_t pixel_count, uint8_t *dst, uint32_t dst_size) {
    uint32_t src_pos = 0;
    uint32_t dst_pos = 0;
    
    while (src_pos < pixel_count && dst_pos + 3 <= dst_size) {
        uint16_t current = src[src_pos];
        uint8_t count = 1;
        
        // Count consecutive identical pixels (max 255)
        while (src_pos + count < pixel_count && 
               src[src_pos + count] == current && 
               count < 255) {
            count++;
        }
        
        // Write run: [count] [pixel_hi] [pixel_lo]
        dst[dst_pos++] = count;
        dst[dst_pos++] = (current >> 8) & 0xFF;
        dst[dst_pos++] = current & 0xFF;
        
        src_pos += count;
    }
    
    return dst_pos;
}
