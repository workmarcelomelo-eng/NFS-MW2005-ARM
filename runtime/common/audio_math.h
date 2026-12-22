/* The inner loops of the game's sound mixer (sub_00825270, sub_00827860, sub_00828CE9). Every sounding voice goes
 * through them, and a police chase has the most voices: a third of the sound thread there. The originals are SSE code
 * that the lifter writes lane by lane. Same operations in the same order, so the same samples bit for bit. */
#ifndef MW_AUDIO_MATH_H
#define MW_AUDIO_MATH_H
#include <arm_neon.h>
#include <stdint.h>
#include <string.h>

/* dst[i] += src[i] * gain, from the last sample to the first. As in the original, samples go one by one until the
 * count is a multiple of 16 and both buffers are aligned, then 16 at a time (at least once, even for a count of 0). */
static inline void audio_mix_add(uint32_t n, float gain, const float* src, float* dst) {
    const int aligned = (((uintptr_t)src | (uintptr_t)dst) & 15u) == 0;
    while ((n & 15u) || !aligned) {
        const uint32_t i = n - 1u;
        dst[(int32_t)i] = src[(int32_t)i] * gain + dst[(int32_t)i];
        if (--n == 0) return;
    }
    int32_t left = (int32_t)n;
    do {
        const float* s = src + left - 16;
        float* d = dst + left - 16;
        const float32x4_t a = vaddq_f32(vmulq_n_f32(vld1q_f32(s), gain), vld1q_f32(d));
        const float32x4_t b = vaddq_f32(vmulq_n_f32(vld1q_f32(s + 4), gain), vld1q_f32(d + 4));
        const float32x4_t c = vaddq_f32(vmulq_n_f32(vld1q_f32(s + 8), gain), vld1q_f32(d + 8));
        const float32x4_t e = vaddq_f32(vmulq_n_f32(vld1q_f32(s + 12), gain), vld1q_f32(d + 12));
        vst1q_f32(d, a); vst1q_f32(d + 4, b); vst1q_f32(d + 8, c); vst1q_f32(d + 12, e);
        left -= 16;
    } while (left > 0);
}

/* A voice at another pitch: position = index + fraction / 2^32, linear interpolation. The original drops the lowest
 * bit of the fraction at every sample. scale: the game's four copies of 2^-31. */
static inline void audio_resample(int32_t n, const float* src, float* dst, uint32_t* index, uint32_t* fraction,
                                  uint32_t whole, uint32_t step, const float* scale) {
    uint32_t at = *index, fr = *fraction;
#define AUDIO_NEXT() do { const uint32_t f_ = (fr & ~1u) + step; at += whole + (f_ < step); fr = f_; } while (0)
    const float32x4_t k = vld1q_f32(scale);
    int32_t left = n;
    for (; left >= 8; left -= 8) {
        float32x4_t out[2];                                /* both written after the 8 reads, as in the original */
        for (int h = 0; h < 2; ++h) {
            float32x2_t p0, p1, p2, p3; uint32x4_t f = vdupq_n_u32(0);
            p0 = vld1_f32(src + (int32_t)at); f = vsetq_lane_u32(fr >> 1, f, 0); AUDIO_NEXT();
            p1 = vld1_f32(src + (int32_t)at); f = vsetq_lane_u32(fr >> 1, f, 1); AUDIO_NEXT();
            p2 = vld1_f32(src + (int32_t)at); f = vsetq_lane_u32(fr >> 1, f, 2); AUDIO_NEXT();
            p3 = vld1_f32(src + (int32_t)at); f = vsetq_lane_u32(fr >> 1, f, 3); AUDIO_NEXT();
            const float32x4_t lo = vcombine_f32(p0, p1), hi = vcombine_f32(p2, p3);
            const float32x4_t a = vuzp1q_f32(lo, hi), b = vuzp2q_f32(lo, hi);
            const float32x4_t t = vmulq_f32(vcvtq_f32_s32(vreinterpretq_s32_u32(f)), k);
            out[h] = vaddq_f32(vmulq_f32(vsubq_f32(b, a), t), a);
        }
        vst1q_f32(dst, out[0]); vst1q_f32(dst + 4, out[1]);
        dst += 8;
    }
    for (uint32_t r = (uint32_t)left & 7u; r; --r) {
        const float a = src[(int32_t)at], b = src[(int32_t)at + 1];
        *dst++ = a + (b - a) * ((float)(int32_t)(fr >> 1) * scale[0]);
        AUDIO_NEXT();
    }
#undef AUDIO_NEXT
    *fraction = fr; *index = at;
}

/* One EA-XA ADPCM block: a header byte (filter, shift) and 14 bytes, high nibble first, to 28 samples.
 * last[0], last[1]: the last sample and the one before. first, second: the filter tables; steps: 16 values per shift. */
static inline void audio_adpcm_block(const uint8_t* src, float* dst, float* last, const float* first, const float* second,
                                     const float* steps) {
    const float a = first[src[0] >> 4], b = second[src[0] >> 4];
    const float* t = steps + (src[0] & 15u) * 16u;
    float y1 = last[0], y2 = last[1];
    for (int i = 0; i < 14; ++i) {
        const uint32_t v = src[1 + i];
        y2 = y1 * a + t[v >> 4] + y2 * b; dst[0] = y2;
        y1 = y2 * a + t[v & 15u] + y1 * b; dst[1] = y1;
        dst += 2;
    }
    last[0] = y1; last[1] = y2;
}
#endif
