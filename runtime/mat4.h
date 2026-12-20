#ifndef NFSMW_MAT4_H
#define NFSMW_MAT4_H
/* 4x4 row-major products for the D3DX shims, four lanes at a time (GCC vector extensions: NEON on the console).
 * Same operations in the same order as the scalar loops, so the same results. Inputs may overlap the output. */
#include <string.h>

typedef float mat4_lane __attribute__((vector_size(16)));

static inline mat4_lane mat4_load(const float* p) { mat4_lane v; memcpy(&v, p, 16); return v; }

static inline mat4_lane mat4_row(const float* v, mat4_lane m0, mat4_lane m1, mat4_lane m2, mat4_lane m3) {
    mat4_lane s = {0.0f, 0.0f, 0.0f, 0.0f};
    s += m0 * v[0];
    s += m1 * v[1];
    s += m2 * v[2];
    s += m3 * v[3];
    return s;
}

static inline void mat4_mul(float out[16], const float a[16], const float b[16]) {
    const mat4_lane b0 = mat4_load(b), b1 = mat4_load(b + 4), b2 = mat4_load(b + 8), b3 = mat4_load(b + 12);
    mat4_lane r[4];
    for (int i = 0; i < 4; ++i) r[i] = mat4_row(a + i * 4, b0, b1, b2, b3);
    memcpy(out, r, sizeof r);
}

static inline void mat4_vec(float out[4], const float v[4], const float m[16]) {
    const mat4_lane r = mat4_row(v, mat4_load(m), mat4_load(m + 4), mat4_load(m + 8), mat4_load(m + 12));
    memcpy(out, &r, sizeof r);
}
#endif
