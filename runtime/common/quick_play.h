#pragma once
/* Accepting a quick play race while its draw (car and track) still spins.
 *
 * sub_007B4580, the message handler of the "quick play brief" screen, spins 30 frames ([+0x5C] counts down, one
 * step per 0xC98356BA) and only the last step stores the drawn car's parts and paint at 0x9BA088. On 0xE1FDE1D1
 * (accepted) it copies 0x9BA088 into the player's car without looking at [+0x5C]. The Accept button opens after a
 * time and the draw counts frames, so on a slow machine the race starts with the parts stored before: the menu's
 * BMW, without its body texture.
 *
 * The draw is then finished first: one step left, from the position before the car and track on screen, so that
 * the step (which moves on by one) ends on those same ones. */
#include <stdint.h>

#define QUICK_PLAY_ACCEPTED 0xE1FDE1D1u
#define QUICK_PLAY_STEP     0xC98356BAu

/* Circular list, next at +0, the head inside the screen object: moves the position at `pos` back by one. */
static inline void quick_play_step_back(uint32_t head, uint32_t pos, uint32_t (*rd)(uint32_t), void (*wr)(uint32_t, uint32_t)) {
    const uint32_t shown = rd(pos);
    uint32_t p = head;
    for (int i = 0; i < 1024 && p; ++i) {
        const uint32_t next = rd(p);
        if (next == shown) { wr(pos, p); return; }
        if (next == head) return;
        p = next;
    }
}
/* 1: the caller must send the screen one QUICK_PLAY_STEP before this message. */
static inline int quick_play_finish_draw(uint32_t message, uint32_t screen, uint32_t (*rd)(uint32_t), void (*wr)(uint32_t, uint32_t)) {
    if (message != QUICK_PLAY_ACCEPTED || (int32_t)rd(screen + 0x5Cu) <= 0) return 0;
    quick_play_step_back(screen + 0x2Cu, screen + 0x34u, rd, wr);
    quick_play_step_back(screen + 0x38u, screen + 0x40u, rd, wr);
    wr(screen + 0x5Cu, 1u);
    return 1;
}
