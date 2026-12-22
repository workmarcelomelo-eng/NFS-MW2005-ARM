/* The game's box and frustum tests (sub_006BE800, sub_006CF2B0), run once per mesh in every view: about 4.5% of the
 * game thread on the RG52 Mini when translated. Same operations in the same order and precision as the x87 code
 * (doubles, with a float store where the game stores one), so the same results bit for bit. */
#ifndef MW_HOT_MATH_H
#define MW_HOT_MATH_H
#include <math.h>

/* An axis-aligned box through a row-major matrix, in place: each term goes to the side its smaller product belongs to.
 * The second product is compared after a float store, the first is not. */
static inline void hot_box_transform(const float* m, float* mn, float* mx) {
    double lo[3] = {m[12], m[13], m[14]}, hi[3] = {m[12], m[13], m[14]};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            const double a = (double)mn[r] * m[r * 4 + c];
            const float b = (float)((double)mx[r] * m[r * 4 + c]);
            if (a < b) { lo[c] += a; hi[c] += b; }
            else { lo[c] += b; hi[c] += a; }
        }
    for (int c = 0; c < 3; ++c) { mn[c] = (float)lo[c]; mx[c] = (float)hi[c]; }
}

/* Box against six planes (x, y, z, d): 0 outside, 1 cut by a plane, 2 inside. */
static inline int hot_box_in_frustum(const float* planes, const float* mn, const float* mx, const float* matrix) {
    float lo[3] = {mn[0], mn[1], mn[2]}, hi[3] = {mx[0], mx[1], mx[2]};
    float c[3], e[3];
    int cut = 0;
    if (matrix) hot_box_transform(matrix, lo, hi);
    for (int i = 0; i < 3; ++i) c[i] = (float)(((double)hi[i] + lo[i]) * 0.5);
    for (int i = 0; i < 3; ++i) e[i] = (float)((double)hi[i] - c[i]);
    for (int p = 0; p < 6; ++p, planes += 4) {
        const double r = fabs((double)planes[1]) * e[1] + fabs((double)planes[2]) * e[2] + fabs((double)planes[0]) * e[0];
        const double s = (double)c[1] * planes[1] + (double)c[2] * planes[2] + (double)c[0] * planes[0] + planes[3];
        if (s + r < 0.0) return 0;
        if (s - r < 0.0) cut = 1;
    }
    return cut ? 1 : 2;
}
#endif
