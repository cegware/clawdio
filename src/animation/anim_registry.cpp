#include "anim_registry.h"

// =============================================================
// Animation Registry — 24 animation definitions
// =============================================================
// { id, frame_count, frame_duration_ms, loop, priority, next_anim, interruptible }

static const anim_def_t _registry[ANIM_COUNT] = {
    // ID                  Frames  Ms    Loop   Pri  Next               Interrupt
    { ANIM_IDLE,             8,   150,  true,    0, ANIM_NONE,         true  },
    { ANIM_LOOK_LEFT,        8,   120,  false,   1, ANIM_NONE,         true  },
    { ANIM_LOOK_RIGHT,       8,   120,  false,   1, ANIM_NONE,         true  },
    { ANIM_BLINK,            8,    80,  false,   2, ANIM_NONE,         false },
    { ANIM_HAPPY_EYES,       8,   100,  true,    3, ANIM_IDLE,         true  },
    { ANIM_CURIOUS,          8,   130,  false,   2, ANIM_NONE,         true  },
    { ANIM_THINKING,         8,   100,  true,    5, ANIM_NONE,         true  },
    { ANIM_WORKING,          8,    80,  true,    5, ANIM_NONE,         true  },
    { ANIM_COMPILING,        8,    90,  true,    5, ANIM_NONE,         true  },
    { ANIM_READING,          8,   110,  true,    5, ANIM_NONE,         true  },
    { ANIM_SURPRISED,        8,   100,  false,   6, ANIM_NONE,         true  },
    { ANIM_COOL,             8,   140,  true,    3, ANIM_IDLE,         true  },
    { ANIM_HAPPY,            8,   100,  true,    4, ANIM_IDLE,         true  },
    { ANIM_JUMPING_JOY,      8,    80,  false,   7, ANIM_HAPPY,        false },
    { ANIM_CELEBRATION,      8,    90,  false,   8, ANIM_HAPPY,        false },
    { ANIM_LOVE,             8,   120,  false,   6, ANIM_IDLE,         true  },
    { ANIM_LOW_TOKENS,       8,   150,  true,    4, ANIM_NONE,         true  },
    { ANIM_ENDING,           8,   130,  true,    6, ANIM_NONE,         false },
    { ANIM_SAD,              8,   160,  true,    5, ANIM_NONE,         true  },
    { ANIM_OVERLOADED,       8,    70,  true,    8, ANIM_NONE,         false },
    { ANIM_ANGRY,            8,    90,  true,    7, ANIM_NONE,         true  },
    { ANIM_ERROR,            8,    60,  true,    9, ANIM_NONE,         false },
    { ANIM_SLEEPING,         8,   200,  true,    1, ANIM_NONE,         true  },
    { ANIM_YAWNING,          8,   140,  false,   2, ANIM_NONE,         true  },
};

const anim_def_t* AnimRegistry::get(anim_id_t id) {
    if (id >= ANIM_COUNT) return nullptr;
    return &_registry[id];
}

const anim_def_t* AnimRegistry::get_all() {
    return _registry;
}
