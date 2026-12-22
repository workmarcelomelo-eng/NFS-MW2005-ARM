/* The sound loops as the lifted code calls them (config/overrides.txt); included by shims_mw.c and by the test that
 * runs them against the original. All cdecl and all registers kept, except the flags. */
#include "audio_math.h"
/* sub_00825270(count, gain, source, destination) */
void mw_mix_add(void) {
    float gain; const uint32_t g = ARG(1); memcpy(&gain, &g, 4);
    audio_mix_add(ARG(0), gain, (const float*)ADDR(ARG(2)), (float*)ADDR(ARG(3)));
    g_esp += 4u;
}
/* sub_00827860(count, source, destination, &index, &fraction, whole step, fraction step) */
void mw_resample(void) {
    audio_resample((int32_t)ARG(0), (const float*)ADDR(ARG(1)), (float*)ADDR(ARG(2)), (uint32_t*)ADDR(ARG(3)),
                   (uint32_t*)ADDR(ARG(4)), ARG(5), ARG(6), (const float*)ADDR(0x90C8D0u));
    g_esp += 4u;
}
/* sub_00828CE9(&{samples left, last sample, the one before, source, destination}): whole blocks until none is left.
 * A block that starts with 0xEE holds raw samples and goes to the game's own sub_00828C6B. */
extern void sub_00828C6B(void);
void mw_adpcm_decode(void) {
    const uint32_t s = ARG(0);
    while ((int32_t)MEM32(s) > 0) {
        const uint32_t src = MEM32(s + 12u), dst = MEM32(s + 16u);
        MEM32(s) = MEM32(s) - 28u;
        if (*(const uint8_t*)ADDR(src) == 0xEEu) {
            const uint32_t r[7] = {g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp}, sp = g_esp;
            g_esp -= 4u; MEM32(g_esp) = s;
            g_esp -= 4u; MEM32(g_esp) = 0x00828D26u;
            sub_00828C6B();
            g_eax = r[0]; g_ecx = r[1]; g_edx = r[2]; g_ebx = r[3]; g_esi = r[4]; g_edi = r[5]; g_ebp = r[6]; g_esp = sp;
            continue;
        }
        audio_adpcm_block((const uint8_t*)ADDR(src), (float*)ADDR(dst), (float*)ADDR(s + 4u), (const float*)ADDR(0x90CDB8u),
                          (const float*)ADDR(0x90CDC8u), (const float*)ADDR(0x90CDD8u));
        MEM32(s + 12u) = src + 15u; MEM32(s + 16u) = dst + 0x70u;
    }
    g_esp += 4u;
}
