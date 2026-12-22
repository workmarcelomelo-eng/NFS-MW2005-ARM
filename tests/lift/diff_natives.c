/* The native bodies under test, as shims_mw.c wraps them (that file needs the whole runtime). */
#undef RECOMP_GENERATED_CODE
#include "arm64_guest.h"
#include "common/hot_math.h"
#define ARG(i) MEM32(g_esp + 4u + 4u * (uint32_t)(i))
static void* gp(uint32_t va) { return va ? (void*)ADDR(va) : (void*)0; }
void mw_box_transform(void) {
    const uint32_t m = ARG(0), mn = ARG(1), mx = ARG(2);
    hot_box_transform((const float*)ADDR(m), (float*)ADDR(mn), (float*)ADDR(mx));
    g_ecx = mn + 12u; g_edx = m + 0x38u;
    g_esp += 4u;
}
void mw_box_in_frustum(void) {
    const float* planes = (const float*)ADDR(MEM32(g_ecx) + 0x140u);
    g_eax = hot_box_in_frustum(planes, (const float*)ADDR(ARG(0)), (const float*)ADDR(ARG(1)), gp(ARG(2)));
    g_esp += 16u;
}
#include "common/audio_natives.inc"
void mw_d3dx_matrix_multiply(void) {}
void mw_d3dx_vec4_transform(void) {}
