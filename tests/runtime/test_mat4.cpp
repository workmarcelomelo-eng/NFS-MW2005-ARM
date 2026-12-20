// runtime/mat4.h against the plain loops it replaces: bit for bit the same.
#include <cstdint>
#include <cstring>
#include "mini_test.h"
#include "mat4.h"

static float value(uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    return (float(int32_t(seed)) / 2147483648.0f) * float(1u << (seed >> 5 & 15));
}

MINI_TEST(Mat4, ProductEqualsTheScalarLoops) {
    uint32_t seed = 1;
    for (int n = 0; n < 2000; ++n) {
        float a[16], b[16], want[16], got[16];
        for (float& x : a) x = value(seed);
        for (float& x : b) x = value(seed);
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) {
            volatile float s = 0.0f;
            for (int k = 0; k < 4; ++k) { volatile float p = a[i * 4 + k] * b[k * 4 + j]; s = s + p; }
            want[i * 4 + j] = s;
        }
        mat4_mul(got, a, b);
        if (std::memcmp(want, got, sizeof want)) { EXPECT_TRUE(false); return; }
        mat4_vec(got, a, b);   // a's first row as a vector
        if (std::memcmp(want, got, 16)) { EXPECT_TRUE(false); return; }
    }
}

MINI_TEST(Mat4, OutputMayBeAnInput) {
    float a[16], b[16], want[16];
    uint32_t seed = 7;
    for (float& x : a) x = value(seed);
    for (float& x : b) x = value(seed);
    mat4_mul(want, a, b);
    mat4_mul(a, a, b);
    EXPECT_EQ(std::memcmp(a, want, sizeof want), 0);
}
MINI_TEST_MAIN()
