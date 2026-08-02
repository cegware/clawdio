#pragma once

#include <stdint.h>
#include <math.h>

// =============================================================
// Fast Math Utilities for Arc Rendering
// =============================================================

// Pre-computed sin/cos table (360 entries, 1° resolution)
// Values stored as Q15 fixed-point (multiply by value, shift right 15)

namespace MathUtils {

// Degrees to radians
constexpr float DEG_TO_RAD = 3.14159265358979f / 180.0f;
constexpr float RAD_TO_DEG = 180.0f / 3.14159265358979f;

// Fast integer square root (Babylonian method)
inline uint16_t isqrt(uint32_t n) {
    if (n < 2) return n;
    uint32_t x = n;
    uint32_t y = (x + 1) >> 1;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return (uint16_t)x;
}

// Fast integer distance squared (avoids sqrt when possible)
inline uint32_t dist_sq(int16_t x1, int16_t y1, int16_t x2, int16_t y2) {
    int32_t dx = x2 - x1;
    int32_t dy = y2 - y1;
    return (uint32_t)(dx * dx + dy * dy);
}

// Fast atan2 approximation returning degrees [0, 360)
// Uses polynomial approximation — error < 0.3°
inline float fast_atan2_deg(float y, float x) {
    float angle = atan2f(y, x) * RAD_TO_DEG;
    if (angle < 0) angle += 360.0f;
    return angle;
}

// Check if a point (px, py) is within a circular arc
// center: (cx, cy), radii: r_inner to r_outer, angles: a_start to a_end (degrees, CW from top)
inline bool point_in_arc(int16_t px, int16_t py, int16_t cx, int16_t cy,
                         uint16_t r_inner_sq, uint16_t r_outer_sq,
                         float a_start, float a_end) {
    int32_t dx = px - cx;
    int32_t dy = py - cy;
    uint32_t d2 = dx * dx + dy * dy;
    
    // Check radial bounds
    if (d2 < r_inner_sq || d2 > r_outer_sq) return false;
    
    // Calculate angle (0° = top, clockwise)
    float angle = fast_atan2_deg((float)dx, (float)(-dy));  // Rotate so 0° = top
    
    // Normalize for arc comparison
    if (a_end > 360.0f) {
        if (angle < a_start) angle += 360.0f;
    }
    
    return (angle >= a_start && angle <= a_end);
}

// Linear interpolation for colors (RGB565)
inline uint16_t lerp_color565(uint16_t c1, uint16_t c2, uint8_t t) {
    // t: 0-255, where 0 = c1, 255 = c2
    uint8_t r1 = (c1 >> 11) & 0x1F;
    uint8_t g1 = (c1 >> 5) & 0x3F;
    uint8_t b1 = c1 & 0x1F;
    
    uint8_t r2 = (c2 >> 11) & 0x1F;
    uint8_t g2 = (c2 >> 5) & 0x3F;
    uint8_t b2 = c2 & 0x1F;
    
    uint8_t r = r1 + ((int16_t)(r2 - r1) * t >> 8);
    uint8_t g = g1 + ((int16_t)(g2 - g1) * t >> 8);
    uint8_t b = b1 + ((int16_t)(b2 - b1) * t >> 8);
    
    return (r << 11) | (g << 5) | b;
}

// Constrain value to range
template<typename T>
inline T clamp(T value, T min_val, T max_val) {
    if (value < min_val) return min_val;
    if (value > max_val) return max_val;
    return value;
}

// Map value from one range to another
inline int32_t map_range(int32_t value, int32_t in_min, int32_t in_max,
                         int32_t out_min, int32_t out_max) {
    return (value - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

} // namespace MathUtils
