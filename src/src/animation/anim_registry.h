#pragma once

#include "anim_types.h"

// =============================================================
// Animation Registry — Lookup table for all 24 animations
// =============================================================

namespace AnimRegistry {

    // Get animation definition by ID
    const anim_def_t* get(anim_id_t id);

    // Get all definitions (array of ANIM_COUNT entries)
    const anim_def_t* get_all();

} // namespace AnimRegistry
