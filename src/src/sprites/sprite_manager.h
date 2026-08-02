#pragma once

#include <stdint.h>
#include "../animation/anim_types.h"
#include "../config/config.h"

// =============================================================
// Sprite Manager — Frame extraction and decoding
// =============================================================

namespace SpriteManager {

    // Initialize the sprite manager
    void init();

    // Decode a specific animation frame into a pixel buffer
    // Parameters:
    //   anim_id  - Which animation (0-23)
    //   frame    - Which frame within the animation (0-7)
    //   buffer   - Destination RGB565 buffer (must be SPRITE_WIDTH * SPRITE_HEIGHT * 2 bytes)
    // Returns: true if successfully decoded, false if data not available
    bool decode_frame(anim_id_t anim_id, uint8_t frame, uint16_t *buffer);

    // Check if sprite data is available for a given animation
    bool has_sprite(anim_id_t anim_id);

    // Get a solid-color placeholder frame (used when real sprites aren't loaded yet)
    void fill_placeholder(uint16_t *buffer, uint16_t color);

} // namespace SpriteManager
