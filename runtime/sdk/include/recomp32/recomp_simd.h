/*
 * recomp_simd.h - the SSE register file and helpers behind tools/lift/simd32.py.
 *
 * Included by recomp_types.h. One V128 type serves both register files: an
 * MMX operand is a V128 whose high quadword is ignored, so every packed
 * integer op is written once and works at 64 or 128 bits.
 *
 * Memory goes through ADDR() like every other lifted access, with memcpy so an
 * unaligned m128 (movups) is fine and no host alignment rule is assumed -- the
 * same code has to compile for ARM64, where the guest image is not at its VA.
 */
#ifndef RECOMP_SIMD_H
#define RECOMP_SIMD_H
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef union {
    float    f32[4];
    double   f64[2];
    uint8_t  u8[16];
    int8_t   i8[16];
    uint16_t u16[8];
    int16_t  i16[8];
    uint32_t u32[4];
    int32_t  i32[4];
    uint64_t u64[2];
    int64_t  i64[2];
} V128;

#ifndef RECOMP_TLS
#define RECOMP_TLS
#endif
extern RECOMP_TLS V128     g_xmm[8];
extern RECOMP_TLS uint32_t g_mxcsr;          /* only the rounding field (bits 13-14) is honoured */

static inline V128 v128_q(uint64_t q) { V128 v; v.u64[0] = q; v.u64[1] = 0; return v; }
static inline V128 v128_d(uint32_t d) { V128 v; memset(&v, 0, sizeof v); v.u32[0] = d; return v; }

static inline V128     rdv128(uint32_t va) { V128 v; memcpy(&v, (const void *)ADDR(va), 16); return v; }
static inline void     wrv128(uint32_t va, V128 v) { memcpy((void *)ADDR(va), &v, 16); }
static inline uint64_t rdm64(uint32_t va) { uint64_t v; memcpy(&v, (const void *)ADDR(va), 8); return v; }
static inline void     wrm64(uint32_t va, uint64_t v) { memcpy((void *)ADDR(va), &v, 8); }
static inline uint32_t rdm32(uint32_t va) { uint32_t v; memcpy(&v, (const void *)ADDR(va), 4); return v; }
static inline void     wrm32(uint32_t va, uint32_t v) { memcpy((void *)ADDR(va), &v, 4); }
static inline float    rdmf32(uint32_t va) { float v; memcpy(&v, (const void *)ADDR(va), 4); return v; }
static inline double   rdmf64(uint32_t va) { double v; memcpy(&v, (const void *)ADDR(va), 8); return v; }

/* Saturation, the lane's own range. The sum or difference is computed a width
 * up, so the clamp can see the overflow. */
static inline int32_t simd_sat_i8 (int32_t v) { return v > 127 ? 127 : v < -128 ? -128 : v; }
static inline int32_t simd_sat_u8 (int32_t v) { return v > 255 ? 255 : v < 0 ? 0 : v; }
static inline int32_t simd_sat_i16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static inline int32_t simd_sat_u16(int32_t v) { return v > 65535 ? 65535 : v < 0 ? 0 : v; }

/* float -> int32. Out of range (and NaN) is the "integer indefinite" value
 * 0x80000000, where a C cast is undefined behaviour. */
static inline int32_t simd_cvtt_i32(double v) {
    return (v >= -2147483648.0 && v < 2147483648.0) ? (int32_t)v : (int32_t)0x80000000;
}
static inline int32_t simd_cvt_i32(double v) {
    double r;
    switch ((g_mxcsr >> 13) & 3) {
    case 0:  /* to nearest, ties to even -- computed, not taken from the host's mode */
             r = floor(v + 0.5);
             if (r - v == 0.5 && fmod(r, 2.0) != 0.0) r -= 1.0;
             break;
    case 1:  r = floor(v); break;
    case 2:  r = ceil(v); break;
    default: r = trunc(v); break;
    }
    return simd_cvtt_i32(r);
}

/* (U)COMISS/SD: an EFLAGS image for the lifter's FK_EFLAGS state.
 * unordered ZF=PF=CF=1; less CF=1; equal ZF=1; OF/SF/AF cleared. */
static inline uint32_t simd_comi_eflags(double a, double b) {
    if (a != a || b != b) return 0x45u;
    if (a < b) return 0x01u;
    if (a == b) return 0x40u;
    return 0u;
}

/* ---- vector helpers (SIMDV) ------------------------------------------------------------------------
 * One function per packed-integer op. On arm64 each is one or two NEON instructions; the *_ref versions are
 * the lane-by-lane definition, used on other hosts and as the reference of tests/runtime/test_simd_neon.cpp.
 * An MMX operand is the low quadword; the high one is ignored by the MMX store. */
#define SIMD_REF(name, body) static inline V128 simd_##name##_ref(V128 d, V128 s) { V128 r = d; int i; (void)i; body return r; }
#define SIMD_LANES(n, expr) for (i = 0; i < (n); i++) { expr; }
SIMD_REF(paddb, SIMD_LANES(16, r.u8[i] = (uint8_t)(d.u8[i] + s.u8[i])))
SIMD_REF(psubb, SIMD_LANES(16, r.u8[i] = (uint8_t)(d.u8[i] - s.u8[i])))
SIMD_REF(paddw, SIMD_LANES(8, r.u16[i] = (uint16_t)(d.u16[i] + s.u16[i])))
SIMD_REF(psubw, SIMD_LANES(8, r.u16[i] = (uint16_t)(d.u16[i] - s.u16[i])))
SIMD_REF(paddd, SIMD_LANES(4, r.u32[i] = (uint32_t)(d.u32[i] + s.u32[i])))
SIMD_REF(psubd, SIMD_LANES(4, r.u32[i] = (uint32_t)(d.u32[i] - s.u32[i])))
SIMD_REF(paddq, SIMD_LANES(2, r.u64[i] = (uint64_t)(d.u64[i] + s.u64[i])))
SIMD_REF(psubq, SIMD_LANES(2, r.u64[i] = (uint64_t)(d.u64[i] - s.u64[i])))
SIMD_REF(paddsb, SIMD_LANES(16, r.u8[i] = (uint8_t)simd_sat_i8((int32_t)d.i8[i] + (int32_t)s.i8[i])))
SIMD_REF(psubsb, SIMD_LANES(16, r.u8[i] = (uint8_t)simd_sat_i8((int32_t)d.i8[i] - (int32_t)s.i8[i])))
SIMD_REF(paddusb, SIMD_LANES(16, r.u8[i] = (uint8_t)simd_sat_u8((int32_t)d.u8[i] + (int32_t)s.u8[i])))
SIMD_REF(psubusb, SIMD_LANES(16, r.u8[i] = (uint8_t)simd_sat_u8((int32_t)d.u8[i] - (int32_t)s.u8[i])))
SIMD_REF(paddsw, SIMD_LANES(8, r.u16[i] = (uint16_t)simd_sat_i16((int32_t)d.i16[i] + (int32_t)s.i16[i])))
SIMD_REF(psubsw, SIMD_LANES(8, r.u16[i] = (uint16_t)simd_sat_i16((int32_t)d.i16[i] - (int32_t)s.i16[i])))
SIMD_REF(paddusw, SIMD_LANES(8, r.u16[i] = (uint16_t)simd_sat_u16((int32_t)d.u16[i] + (int32_t)s.u16[i])))
SIMD_REF(psubusw, SIMD_LANES(8, r.u16[i] = (uint16_t)simd_sat_u16((int32_t)d.u16[i] - (int32_t)s.u16[i])))
SIMD_REF(pcmpeqb, SIMD_LANES(16, r.u8[i] = d.u8[i] == s.u8[i] ? (uint8_t)~(uint8_t)0 : 0))
SIMD_REF(pcmpgtb, SIMD_LANES(16, r.u8[i] = d.i8[i] > s.i8[i] ? (uint8_t)~(uint8_t)0 : 0))
SIMD_REF(pcmpeqw, SIMD_LANES(8, r.u16[i] = d.u16[i] == s.u16[i] ? (uint16_t)~(uint16_t)0 : 0))
SIMD_REF(pcmpgtw, SIMD_LANES(8, r.u16[i] = d.i16[i] > s.i16[i] ? (uint16_t)~(uint16_t)0 : 0))
SIMD_REF(pcmpeqd, SIMD_LANES(4, r.u32[i] = d.u32[i] == s.u32[i] ? (uint32_t)~(uint32_t)0 : 0))
SIMD_REF(pcmpgtd, SIMD_LANES(4, r.u32[i] = d.i32[i] > s.i32[i] ? (uint32_t)~(uint32_t)0 : 0))
SIMD_REF(pmullw, SIMD_LANES(8, r.u16[i] = (uint16_t)((int32_t)d.i16[i] * (int32_t)s.i16[i])))
SIMD_REF(pmulhw, SIMD_LANES(8, r.u16[i] = (uint16_t)(((int32_t)d.i16[i] * (int32_t)s.i16[i]) >> 16)))
SIMD_REF(pmulhuw, SIMD_LANES(8, r.u16[i] = (uint16_t)(((uint32_t)d.u16[i] * (uint32_t)s.u16[i]) >> 16)))
SIMD_REF(pmaxsw, SIMD_LANES(8, r.i16[i] = d.i16[i] > s.i16[i] ? d.i16[i] : s.i16[i]))
SIMD_REF(pminsw, SIMD_LANES(8, r.i16[i] = d.i16[i] < s.i16[i] ? d.i16[i] : s.i16[i]))
SIMD_REF(pmaxub, SIMD_LANES(16, r.u8[i] = d.u8[i] > s.u8[i] ? d.u8[i] : s.u8[i]))
SIMD_REF(pminub, SIMD_LANES(16, r.u8[i] = d.u8[i] < s.u8[i] ? d.u8[i] : s.u8[i]))
SIMD_REF(pavgb, SIMD_LANES(16, r.u8[i] = (uint8_t)(((uint32_t)d.u8[i] + (uint32_t)s.u8[i] + 1u) >> 1)))
SIMD_REF(pavgw, SIMD_LANES(8, r.u16[i] = (uint16_t)(((uint32_t)d.u16[i] + (uint32_t)s.u16[i] + 1u) >> 1)))
SIMD_REF(pmaddwd, SIMD_LANES(4, r.u32[i] = (uint32_t)((int32_t)d.i16[2*i] * s.i16[2*i]) + (uint32_t)((int32_t)d.i16[2*i+1] * s.i16[2*i+1])))
SIMD_REF(packsswb, SIMD_LANES(8, r.u8[i] = (uint8_t)simd_sat_i8(d.i16[i]); r.u8[8 + i] = (uint8_t)simd_sat_i8(s.i16[i])))
SIMD_REF(packsswb_64, SIMD_LANES(4, r.u8[i] = (uint8_t)simd_sat_i8(d.i16[i]); r.u8[4 + i] = (uint8_t)simd_sat_i8(s.i16[i])))
SIMD_REF(packuswb, SIMD_LANES(8, r.u8[i] = (uint8_t)simd_sat_u8(d.i16[i]); r.u8[8 + i] = (uint8_t)simd_sat_u8(s.i16[i])))
SIMD_REF(packuswb_64, SIMD_LANES(4, r.u8[i] = (uint8_t)simd_sat_u8(d.i16[i]); r.u8[4 + i] = (uint8_t)simd_sat_u8(s.i16[i])))
SIMD_REF(packssdw, SIMD_LANES(4, r.u16[i] = (uint16_t)simd_sat_i16(d.i32[i]); r.u16[4 + i] = (uint16_t)simd_sat_i16(s.i32[i])))
SIMD_REF(packssdw_64, SIMD_LANES(2, r.u16[i] = (uint16_t)simd_sat_i16(d.i32[i]); r.u16[2 + i] = (uint16_t)simd_sat_i16(s.i32[i])))
SIMD_REF(punpcklbw, SIMD_LANES(8, r.u8[2*i] = d.u8[i]; r.u8[2*i+1] = s.u8[i]))
SIMD_REF(punpckhbw, SIMD_LANES(8, r.u8[2*i] = d.u8[8 + i]; r.u8[2*i+1] = s.u8[8 + i]))
SIMD_REF(punpckhbw_64, SIMD_LANES(4, r.u8[2*i] = d.u8[4 + i]; r.u8[2*i+1] = s.u8[4 + i]))
SIMD_REF(punpcklwd, SIMD_LANES(4, r.u16[2*i] = d.u16[i]; r.u16[2*i+1] = s.u16[i]))
SIMD_REF(punpckhwd, SIMD_LANES(4, r.u16[2*i] = d.u16[4 + i]; r.u16[2*i+1] = s.u16[4 + i]))
SIMD_REF(punpckhwd_64, SIMD_LANES(2, r.u16[2*i] = d.u16[2 + i]; r.u16[2*i+1] = s.u16[2 + i]))
SIMD_REF(punpckldq, SIMD_LANES(2, r.u32[2*i] = d.u32[i]; r.u32[2*i+1] = s.u32[i]))
SIMD_REF(punpckhdq, SIMD_LANES(2, r.u32[2*i] = d.u32[2 + i]; r.u32[2*i+1] = s.u32[2 + i]))
SIMD_REF(punpckhdq_64, SIMD_LANES(1, r.u32[2*i] = d.u32[1 + i]; r.u32[2*i+1] = s.u32[1 + i]))
SIMD_REF(punpcklqdq, SIMD_LANES(1, r.u64[2*i] = d.u64[i]; r.u64[2*i+1] = s.u64[i]))
SIMD_REF(punpckhqdq, SIMD_LANES(1, r.u64[2*i] = d.u64[1 + i]; r.u64[2*i+1] = s.u64[1 + i]))
SIMD_REF(and, SIMD_LANES(2, r.u64[i] = d.u64[i] & s.u64[i]))
SIMD_REF(or, SIMD_LANES(2, r.u64[i] = d.u64[i] | s.u64[i]))
SIMD_REF(xor, SIMD_LANES(2, r.u64[i] = d.u64[i] ^ s.u64[i]))
SIMD_REF(andn, SIMD_LANES(2, r.u64[i] = ~d.u64[i] & s.u64[i]))
#define SIMD_SHREF(name, n, body) static inline V128 simd_##name##_ref(V128 d, uint64_t c) { V128 r = d; int i; for (i = 0; i < (n); i++) { body; } return r; }
SIMD_SHREF(psllw, 8, r.u16[i] = c > 15u ? 0 : (uint16_t)(d.u16[i] << c))
SIMD_SHREF(psrlw, 8, r.u16[i] = c > 15u ? 0 : (uint16_t)(d.u16[i] >> c))
SIMD_SHREF(psraw, 8, r.i16[i] = (int16_t)(d.i16[i] >> (c > 15u ? 15 : (int)c)))
SIMD_SHREF(pslld, 4, r.u32[i] = c > 31u ? 0 : (uint32_t)(d.u32[i] << c))
SIMD_SHREF(psrld, 4, r.u32[i] = c > 31u ? 0 : (uint32_t)(d.u32[i] >> c))
SIMD_SHREF(psrad, 4, r.i32[i] = (int32_t)(d.i32[i] >> (c > 31u ? 31 : (int)c)))
SIMD_SHREF(psllq, 2, r.u64[i] = c > 63u ? 0 : (uint64_t)(d.u64[i] << c))
SIMD_SHREF(psrlq, 2, r.u64[i] = c > 63u ? 0 : (uint64_t)(d.u64[i] >> c))

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
typedef uint8x16_t SIMDV;
static inline SIMDV simdv_x(const V128 *p) { return vld1q_u8(p->u8); }
static inline SIMDV simdv_m(const uint64_t *p) { return vreinterpretq_u8_u64(vcombine_u64(vld1_u64(p), vdup_n_u64(0))); }
static inline SIMDV simdv_rd128(uint32_t va) { return vld1q_u8((const uint8_t *)ADDR(va)); }
static inline SIMDV simdv_rd64(uint32_t va) { return vcombine_u8(vld1_u8((const uint8_t *)ADDR(va)), vdup_n_u8(0)); }
static inline void simdv_setx(V128 *p, SIMDV v) { vst1q_u8(p->u8, v); }
static inline void simdv_setm(uint64_t *p, SIMDV v) { vst1_u64(p, vget_low_u64(vreinterpretq_u64_u8(v))); }
static inline void simdv_wr128(uint32_t va, SIMDV v) { vst1q_u8((uint8_t *)ADDR(va), v); }
static inline SIMDV simdv_paddb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vaddq_u8(d, s); }
static inline SIMDV simdv_psubb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vsubq_u8(d, s); }
static inline SIMDV simdv_paddw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vaddq_u16(d, s)); }
static inline SIMDV simdv_psubw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vsubq_u16(d, s)); }
static inline SIMDV simdv_paddd(SIMDV dv, SIMDV sv) { uint32x4_t d = vreinterpretq_u32_u8(dv), s = vreinterpretq_u32_u8(sv); return vreinterpretq_u8_u32(vaddq_u32(d, s)); }
static inline SIMDV simdv_psubd(SIMDV dv, SIMDV sv) { uint32x4_t d = vreinterpretq_u32_u8(dv), s = vreinterpretq_u32_u8(sv); return vreinterpretq_u8_u32(vsubq_u32(d, s)); }
static inline SIMDV simdv_paddq(SIMDV dv, SIMDV sv) { uint64x2_t d = vreinterpretq_u64_u8(dv), s = vreinterpretq_u64_u8(sv); return vreinterpretq_u8_u64(vaddq_u64(d, s)); }
static inline SIMDV simdv_psubq(SIMDV dv, SIMDV sv) { uint64x2_t d = vreinterpretq_u64_u8(dv), s = vreinterpretq_u64_u8(sv); return vreinterpretq_u8_u64(vsubq_u64(d, s)); }
static inline SIMDV simdv_paddsb(SIMDV dv, SIMDV sv) { int8x16_t d = vreinterpretq_s8_u8(dv), s = vreinterpretq_s8_u8(sv); return vreinterpretq_u8_s8(vqaddq_s8(d, s)); }
static inline SIMDV simdv_psubsb(SIMDV dv, SIMDV sv) { int8x16_t d = vreinterpretq_s8_u8(dv), s = vreinterpretq_s8_u8(sv); return vreinterpretq_u8_s8(vqsubq_s8(d, s)); }
static inline SIMDV simdv_paddusb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vqaddq_u8(d, s); }
static inline SIMDV simdv_psubusb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vqsubq_u8(d, s); }
static inline SIMDV simdv_paddsw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s16(vqaddq_s16(d, s)); }
static inline SIMDV simdv_psubsw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s16(vqsubq_s16(d, s)); }
static inline SIMDV simdv_paddusw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vqaddq_u16(d, s)); }
static inline SIMDV simdv_psubusw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vqsubq_u16(d, s)); }
static inline SIMDV simdv_pcmpeqb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vceqq_u8(d, s); }
static inline SIMDV simdv_pcmpgtb(SIMDV dv, SIMDV sv) { int8x16_t d = vreinterpretq_s8_u8(dv), s = vreinterpretq_s8_u8(sv); return vcgtq_s8(d, s); }
static inline SIMDV simdv_pcmpeqw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vceqq_u16(d, s)); }
static inline SIMDV simdv_pcmpgtw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_u16(vcgtq_s16(d, s)); }
static inline SIMDV simdv_pcmpeqd(SIMDV dv, SIMDV sv) { uint32x4_t d = vreinterpretq_u32_u8(dv), s = vreinterpretq_u32_u8(sv); return vreinterpretq_u8_u32(vceqq_u32(d, s)); }
static inline SIMDV simdv_pcmpgtd(SIMDV dv, SIMDV sv) { int32x4_t d = vreinterpretq_s32_u8(dv), s = vreinterpretq_s32_u8(sv); return vreinterpretq_u8_u32(vcgtq_s32(d, s)); }
static inline SIMDV simdv_pmullw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vmulq_u16(d, s)); }
static inline SIMDV simdv_pmulhw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s16(vuzp2q_s16(vreinterpretq_s16_s32(vmull_s16(vget_low_s16(d), vget_low_s16(s))), vreinterpretq_s16_s32(vmull_high_s16(d, s)))); }
static inline SIMDV simdv_pmulhuw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vuzp2q_u16(vreinterpretq_u16_u32(vmull_u16(vget_low_u16(d), vget_low_u16(s))), vreinterpretq_u16_u32(vmull_high_u16(d, s)))); }
static inline SIMDV simdv_pmaxsw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s16(vmaxq_s16(d, s)); }
static inline SIMDV simdv_pminsw(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s16(vminq_s16(d, s)); }
static inline SIMDV simdv_pmaxub(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vmaxq_u8(d, s); }
static inline SIMDV simdv_pminub(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vminq_u8(d, s); }
static inline SIMDV simdv_pavgb(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vrhaddq_u8(d, s); }
static inline SIMDV simdv_pavgw(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vrhaddq_u16(d, s)); }
static inline SIMDV simdv_pmaddwd(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s32(vpaddq_s32(vmull_s16(vget_low_s16(d), vget_low_s16(s)), vmull_high_s16(d, s))); }
static inline SIMDV simdv_packsswb(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s8(vqmovn_high_s16(vqmovn_s16(d), s)); }
static inline SIMDV simdv_packuswb(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vqmovun_high_s16(vqmovun_s16(d), s); }
static inline SIMDV simdv_packssdw(SIMDV dv, SIMDV sv) { int32x4_t d = vreinterpretq_s32_u8(dv), s = vreinterpretq_s32_u8(sv); return vreinterpretq_u8_s16(vqmovn_high_s32(vqmovn_s32(d), s)); }
static inline SIMDV simdv_packsswb_64(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vreinterpretq_u8_s8(vcombine_s8(vqmovn_s16(vcombine_s16(vget_low_s16(d), vget_low_s16(s))), vdup_n_s8(0))); }
static inline SIMDV simdv_packuswb_64(SIMDV dv, SIMDV sv) { int16x8_t d = vreinterpretq_s16_u8(dv), s = vreinterpretq_s16_u8(sv); return vcombine_u8(vqmovun_s16(vcombine_s16(vget_low_s16(d), vget_low_s16(s))), vdup_n_u8(0)); }
static inline SIMDV simdv_packssdw_64(SIMDV dv, SIMDV sv) { int32x4_t d = vreinterpretq_s32_u8(dv), s = vreinterpretq_s32_u8(sv); return vreinterpretq_u8_s16(vcombine_s16(vqmovn_s32(vcombine_s32(vget_low_s32(d), vget_low_s32(s))), vdup_n_s16(0))); }
static inline SIMDV simdv_punpcklbw(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vzip1q_u8(d, s); }
static inline SIMDV simdv_punpckhbw(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vzip2q_u8(d, s); }
static inline SIMDV simdv_punpckhbw_64(SIMDV dv, SIMDV sv) { SIMDV z = simdv_punpcklbw(dv, sv); return vextq_u8(z, z, 8); }
static inline SIMDV simdv_punpcklwd(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vzip1q_u16(d, s)); }
static inline SIMDV simdv_punpckhwd(SIMDV dv, SIMDV sv) { uint16x8_t d = vreinterpretq_u16_u8(dv), s = vreinterpretq_u16_u8(sv); return vreinterpretq_u8_u16(vzip2q_u16(d, s)); }
static inline SIMDV simdv_punpckhwd_64(SIMDV dv, SIMDV sv) { SIMDV z = simdv_punpcklwd(dv, sv); return vextq_u8(z, z, 8); }
static inline SIMDV simdv_punpckldq(SIMDV dv, SIMDV sv) { uint32x4_t d = vreinterpretq_u32_u8(dv), s = vreinterpretq_u32_u8(sv); return vreinterpretq_u8_u32(vzip1q_u32(d, s)); }
static inline SIMDV simdv_punpckhdq(SIMDV dv, SIMDV sv) { uint32x4_t d = vreinterpretq_u32_u8(dv), s = vreinterpretq_u32_u8(sv); return vreinterpretq_u8_u32(vzip2q_u32(d, s)); }
static inline SIMDV simdv_punpckhdq_64(SIMDV dv, SIMDV sv) { SIMDV z = simdv_punpckldq(dv, sv); return vextq_u8(z, z, 8); }
static inline SIMDV simdv_punpcklqdq(SIMDV dv, SIMDV sv) { uint64x2_t d = vreinterpretq_u64_u8(dv), s = vreinterpretq_u64_u8(sv); return vreinterpretq_u8_u64(vzip1q_u64(d, s)); }
static inline SIMDV simdv_punpckhqdq(SIMDV dv, SIMDV sv) { uint64x2_t d = vreinterpretq_u64_u8(dv), s = vreinterpretq_u64_u8(sv); return vreinterpretq_u8_u64(vzip2q_u64(d, s)); }
static inline SIMDV simdv_and(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vandq_u8(d, s); }
static inline SIMDV simdv_or(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vorrq_u8(d, s); }
static inline SIMDV simdv_xor(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return veorq_u8(d, s); }
static inline SIMDV simdv_andn(SIMDV dv, SIMDV sv) { uint8x16_t d = dv, s = sv; return vbicq_u8(s, d); }
static inline SIMDV simdv_psllw(SIMDV d, uint64_t c) { return c > 15u ? vdupq_n_u8(0) : vreinterpretq_u8_u16(vshlq_u16(vreinterpretq_u16_u8(d), vdupq_n_s16((int16_t)c))); }
static inline SIMDV simdv_psrlw(SIMDV d, uint64_t c) { return c > 15u ? vdupq_n_u8(0) : vreinterpretq_u8_u16(vshlq_u16(vreinterpretq_u16_u8(d), vdupq_n_s16((int16_t)-(int64_t)c))); }
static inline SIMDV simdv_psraw(SIMDV d, uint64_t c) { return vreinterpretq_u8_s16(vshlq_s16(vreinterpretq_s16_u8(d), vdupq_n_s16((int16_t)-(int64_t)(c > 15u ? 15u : c)))); }
static inline SIMDV simdv_pslld(SIMDV d, uint64_t c) { return c > 31u ? vdupq_n_u8(0) : vreinterpretq_u8_u32(vshlq_u32(vreinterpretq_u32_u8(d), vdupq_n_s32((int32_t)c))); }
static inline SIMDV simdv_psrld(SIMDV d, uint64_t c) { return c > 31u ? vdupq_n_u8(0) : vreinterpretq_u8_u32(vshlq_u32(vreinterpretq_u32_u8(d), vdupq_n_s32((int32_t)-(int64_t)c))); }
static inline SIMDV simdv_psrad(SIMDV d, uint64_t c) { return vreinterpretq_u8_s32(vshlq_s32(vreinterpretq_s32_u8(d), vdupq_n_s32((int32_t)-(int64_t)(c > 31u ? 31u : c)))); }
static inline SIMDV simdv_psllq(SIMDV d, uint64_t c) { return c > 63u ? vdupq_n_u8(0) : vreinterpretq_u8_u64(vshlq_u64(vreinterpretq_u64_u8(d), vdupq_n_s64((int64_t)c))); }
static inline SIMDV simdv_psrlq(SIMDV d, uint64_t c) { return c > 63u ? vdupq_n_u8(0) : vreinterpretq_u8_u64(vshlq_u64(vreinterpretq_u64_u8(d), vdupq_n_s64((int64_t)-(int64_t)c))); }
#else
typedef V128 SIMDV;
static inline SIMDV simdv_x(const V128 *p) { return *p; }
static inline SIMDV simdv_m(const uint64_t *p) { return v128_q(*p); }
static inline SIMDV simdv_rd128(uint32_t va) { return rdv128(va); }
static inline SIMDV simdv_rd64(uint32_t va) { return v128_q(rdm64(va)); }
static inline void simdv_setx(V128 *p, SIMDV v) { *p = v; }
static inline void simdv_setm(uint64_t *p, SIMDV v) { *p = v.u64[0]; }
static inline void simdv_wr128(uint32_t va, SIMDV v) { wrv128(va, v); }
#define simdv_paddb simd_paddb_ref
#define simdv_psubb simd_psubb_ref
#define simdv_paddw simd_paddw_ref
#define simdv_psubw simd_psubw_ref
#define simdv_paddd simd_paddd_ref
#define simdv_psubd simd_psubd_ref
#define simdv_paddq simd_paddq_ref
#define simdv_psubq simd_psubq_ref
#define simdv_paddsb simd_paddsb_ref
#define simdv_psubsb simd_psubsb_ref
#define simdv_paddusb simd_paddusb_ref
#define simdv_psubusb simd_psubusb_ref
#define simdv_paddsw simd_paddsw_ref
#define simdv_psubsw simd_psubsw_ref
#define simdv_paddusw simd_paddusw_ref
#define simdv_psubusw simd_psubusw_ref
#define simdv_pcmpeqb simd_pcmpeqb_ref
#define simdv_pcmpgtb simd_pcmpgtb_ref
#define simdv_pcmpeqw simd_pcmpeqw_ref
#define simdv_pcmpgtw simd_pcmpgtw_ref
#define simdv_pcmpeqd simd_pcmpeqd_ref
#define simdv_pcmpgtd simd_pcmpgtd_ref
#define simdv_pmullw simd_pmullw_ref
#define simdv_pmulhw simd_pmulhw_ref
#define simdv_pmulhuw simd_pmulhuw_ref
#define simdv_pmaxsw simd_pmaxsw_ref
#define simdv_pminsw simd_pminsw_ref
#define simdv_pmaxub simd_pmaxub_ref
#define simdv_pminub simd_pminub_ref
#define simdv_pavgb simd_pavgb_ref
#define simdv_pavgw simd_pavgw_ref
#define simdv_pmaddwd simd_pmaddwd_ref
#define simdv_packsswb simd_packsswb_ref
#define simdv_packsswb_64 simd_packsswb_64_ref
#define simdv_packuswb simd_packuswb_ref
#define simdv_packuswb_64 simd_packuswb_64_ref
#define simdv_packssdw simd_packssdw_ref
#define simdv_packssdw_64 simd_packssdw_64_ref
#define simdv_punpcklbw simd_punpcklbw_ref
#define simdv_punpckhbw simd_punpckhbw_ref
#define simdv_punpckhbw_64 simd_punpckhbw_64_ref
#define simdv_punpcklwd simd_punpcklwd_ref
#define simdv_punpckhwd simd_punpckhwd_ref
#define simdv_punpckhwd_64 simd_punpckhwd_64_ref
#define simdv_punpckldq simd_punpckldq_ref
#define simdv_punpckhdq simd_punpckhdq_ref
#define simdv_punpckhdq_64 simd_punpckhdq_64_ref
#define simdv_punpcklqdq simd_punpcklqdq_ref
#define simdv_punpckhqdq simd_punpckhqdq_ref
#define simdv_and simd_and_ref
#define simdv_or simd_or_ref
#define simdv_xor simd_xor_ref
#define simdv_andn simd_andn_ref
#define simdv_psllw simd_psllw_ref
#define simdv_psrlw simd_psrlw_ref
#define simdv_psraw simd_psraw_ref
#define simdv_pslld simd_pslld_ref
#define simdv_psrld simd_psrld_ref
#define simdv_psrad simd_psrad_ref
#define simdv_psllq simd_psllq_ref
#define simdv_psrlq simd_psrlq_ref
#endif

#endif
