/* One row of a story movie from YUV 4:2:0 to BGRA, two pixels per chroma sample: what speed.exe's sub_007F91BD does
 * with MMX and three tables of four words (a quarter of the decoding time on the RG52 Mini). Same result, byte for byte. */
#ifndef MW_MOVIE_ROW_H
#define MW_MOVIE_ROW_H
#include <stdint.h>
#include <string.h>

typedef struct { const uint8_t *y, *u, *v; const int16_t *ty, *tu, *tv; } MovieRow;   /* tables: 256 x 4 words */

static inline void movie_row_ref(uint8_t *dst, const MovieRow *r, uint32_t pairs) {
    for (uint32_t i = 0; i < pairs; i++)
        for (int p = 0; p < 2; p++)
            for (int c = 0; c < 4; c++) {
                const int16_t w = (int16_t)(r->ty[r->y[2 * i + p] * 4 + c] + r->tu[r->u[i] * 4 + c] + r->tv[r->v[i] * 4 + c]);
                *dst++ = (uint8_t)(w < 0 ? 0 : w > 255 ? 255 : w);
            }
}

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
/* The luma table the game builds is (y, y, y, 255); any other goes the long way. */
static inline int movie_luma_is_plain(const int16_t *ty) {
    int16x8_t bad = vdupq_n_s16(0), want = {0, 0, 0, 255, 1, 1, 1, 255};
    const int16x8_t step = {2, 2, 2, 0, 2, 2, 2, 0};
    for (int i = 0; i < 1024; i += 8, want = vaddq_s16(want, step)) bad = vorrq_s16(bad, veorq_s16(vld1q_s16(ty + i), want));
    return vmaxvq_u16(vreinterpretq_u16_s16(bad)) == 0;
}
static inline void movie_row(uint8_t *dst, const MovieRow *r, uint32_t pairs) {
    if (!movie_luma_is_plain(r->ty)) { movie_row_ref(dst, r, pairs); return; }
    const int16x4_t alpha = {0, 0, 0, 255};
    const uint8x16_t spread = {0, 255, 0, 255, 0, 255, 255, 255, 1, 255, 1, 255, 1, 255, 255, 255};
    const uint8_t *y = r->y, *u = r->u, *v = r->v;
    uint32_t i = 0;
    for (; i + 2 <= pairs; i += 2, dst += 16) {
        uint32_t four; memcpy(&four, y + 2 * i, 4);
        const uint8x16_t luma = vreinterpretq_u8_u32(vdupq_n_u32(four));
        const int16x4_t a = vadd_s16(vadd_s16(vld1_s16(r->tu + u[i] * 4), vld1_s16(r->tv + v[i] * 4)), alpha);
        const int16x4_t b = vadd_s16(vadd_s16(vld1_s16(r->tu + u[i + 1] * 4), vld1_s16(r->tv + v[i + 1] * 4)), alpha);
        const int16x8_t l0 = vreinterpretq_s16_u8(vqtbl1q_u8(luma, spread));
        const int16x8_t l1 = vreinterpretq_s16_u8(vqtbl1q_u8(vextq_u8(luma, luma, 2), spread));
        vst1q_u8(dst, vqmovun_high_s16(vqmovun_s16(vaddq_s16(l0, vcombine_s16(a, a))), vaddq_s16(l1, vcombine_s16(b, b))));
    }
    if (i < pairs) { const MovieRow tail = {y + 2 * i, u + i, v + i, r->ty, r->tu, r->tv}; movie_row_ref(dst, &tail, pairs - i); }
}
#else
#define movie_row movie_row_ref
#endif
#endif
