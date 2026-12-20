// The alpha test added to pixel shaders (runtime/common/alpha_test_glsl.h): one shader per comparison, and no
// discard at all when the test is off, so the GPU can drop hidden pixels of opaque objects.
#include "mini_test.h"
#include "alpha_test_glsl.h"
#include <string>

static bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

MINI_TEST(AlphaTestGlsl, OffAndAlwaysShareTheShaderWithoutDiscard) {
    EXPECT_EQ(alphaTestKey(false, 5), 0u);
    EXPECT_EQ(alphaTestKey(true, 8), 0u);
    EXPECT_TRUE(alphaTestGLSL(0).empty());
}
MINI_TEST(AlphaTestGlsl, EveryComparisonDiscardsTheOpposite) {
    const char* const fails[8] = {"", "true", "at_a >= at_r", "at_a != at_r", "at_a > at_r", "at_a <= at_r", "at_a == at_r", "at_a < at_r"};
    for (unsigned f = 1; f <= 7; ++f) {
        EXPECT_EQ(alphaTestKey(true, f), f);
        EXPECT_TRUE(has(alphaTestGLSL(f), (std::string("if (") + fails[f] + ") discard;").c_str()));
    }
}
MINI_TEST(AlphaTestGlsl, ComparesInEightBitsLikeDirect3D) {
    EXPECT_TRUE(has(alphaTestGLSL(5), "floor(clamp(gl_FragColor.a, 0.0, 1.0) * 255.0 + 0.5)"));
    EXPECT_TRUE(has(alphaTestGLSL(5), "u_alphaTest.y"));
}
MINI_TEST(AlphaTestGlsl, UnknownComparisonIsOff) { EXPECT_EQ(alphaTestKey(true, 0), 0u); EXPECT_EQ(alphaTestKey(true, 99), 0u); }
MINI_TEST_MAIN()
