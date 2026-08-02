#include "sprite_manager.h"
#include "sprite_data.h"
#include "rle_codec.h"
#include "../utils/debug.h"
#include "../config/config.h"

// =============================================================
// Sprite Manager Implementation
// =============================================================

void SpriteManager::init() {
    LOG_SPRITE("Sprite Manager initialized");
    LOG_SPRITE("Frame size: %dx%d = %d bytes", SPRITE_WIDTH, SPRITE_HEIGHT, SPRITE_FRAME_BYTES);
}

bool SpriteManager::decode_frame(anim_id_t anim_id, uint8_t frame, uint16_t *buffer) {
    if (anim_id >= ANIM_COUNT || frame >= SPRITE_FRAMES) {
        LOG_SPRITE("Invalid anim_id=%d or frame=%d", anim_id, frame);
        return false;
    }
    
    const sprite_sheet_t *sheet = sprite_get_sheet(anim_id);
    if (sheet == nullptr || sheet->frames[frame] == nullptr) {
        // No sprite data available — fill with placeholder color
        uint16_t color;
        switch (anim_id) {
            case ANIM_HAPPY:
            case ANIM_JUMPING_JOY:
            case ANIM_CELEBRATION:
                color = 0x3E08;  // Green
                break;
            case ANIM_SAD:
            case ANIM_ENDING:
            case ANIM_OVERLOADED:
            case ANIM_ANGRY:
            case ANIM_ERROR:
                color = 0xC800;  // Red
                break;
            case ANIM_SLEEPING:
            case ANIM_YAWNING:
                color = 0x339F;  // Blue
                break;
            default:
                color = 0xD2AA;  // Orange (default companion color)
                break;
        }
        fill_placeholder(buffer, color);
        return true;
    }
    
    // Decode RLE data
    uint32_t pixel_count = SPRITE_WIDTH * SPRITE_HEIGHT;
    RLE::decode(sheet->frames[frame], buffer, pixel_count);
    
    return true;
}

bool SpriteManager::has_sprite(anim_id_t anim_id) {
    if (anim_id >= ANIM_COUNT) return false;
    const sprite_sheet_t *sheet = sprite_get_sheet(anim_id);
    return (sheet != nullptr && sheet->frames[0] != nullptr);
}

void SpriteManager::fill_placeholder(uint16_t *buffer, uint16_t color) {
    // Draw a simple placeholder: colored square with black border
    uint32_t total = SPRITE_WIDTH * SPRITE_HEIGHT;
    
    for (uint32_t i = 0; i < total; i++) {
        uint16_t x = i % SPRITE_WIDTH;
        uint16_t y = i / SPRITE_WIDTH;
        
        // Black background with centered colored rectangle (simulating the mascot shape)
        bool in_body = (x >= 24 && x < 104 && y >= 24 && y < 96);
        bool in_leg_l = (x >= 32 && x < 48 && y >= 96 && y < 112);
        bool in_leg_r = (x >= 80 && x < 96 && y >= 96 && y < 112);
        bool in_ear_l = (x >= 16 && x < 32 && y >= 24 && y < 48);
        bool in_ear_r = (x >= 96 && x < 112 && y >= 24 && y < 48);
        bool in_eye_l = (x >= 40 && x < 52 && y >= 40 && y < 56);
        bool in_eye_r = (x >= 76 && x < 88 && y >= 40 && y < 56);
        bool in_mouth = (x >= 48 && x < 80 && y >= 64 && y < 72);
        
        if (in_eye_l || in_eye_r || in_mouth) {
            buffer[i] = COLOR_BLACK;  // Eyes and mouth
        } else if (in_body || in_leg_l || in_leg_r || in_ear_l || in_ear_r) {
            buffer[i] = color;  // Body
        } else {
            buffer[i] = COLOR_BLACK;  // Background
        }
    }
}
