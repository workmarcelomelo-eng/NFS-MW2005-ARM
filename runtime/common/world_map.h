#pragma once
/* The world map's keys. Beside its zoom the map draws the d-pad's left and right, but there they change the list above it
 * ("< PROVA >"); the zoom answers only to the triggers. The messages of the screen (its handler, sub_0055B0C0, is reached
 * only through its table) are changed on the way in: left and right zoom, as drawn, and the triggers change the
 * list (the screen never hears of L1 and R1). While the panel that shows and hides icons is open (+0x170) left and right keep their use there. */
#include <stdint.h>

#define FE_PAD_LEFT     0x9120409Eu
#define FE_PAD_RIGHT    0xB5971BF1u
#define FE_PAD_LTRIGGER 0x5073EF13u
#define FE_PAD_RTRIGGER 0xD9FEEC59u

static inline uint32_t world_map_message(uint32_t message, int icons_open) {
    if (icons_open) return message;
    switch (message) {
    case FE_PAD_LEFT: return FE_PAD_LTRIGGER;
    case FE_PAD_RIGHT: return FE_PAD_RTRIGGER;
    case FE_PAD_LTRIGGER: return FE_PAD_LEFT;
    case FE_PAD_RTRIGGER: return FE_PAD_RIGHT;
    default: return message;
    }
}
