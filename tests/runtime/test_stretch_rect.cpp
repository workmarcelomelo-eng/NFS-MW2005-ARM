// StretchRect rectangles to glBlitFramebuffer boxes (runtime/common/stretch_rect.h): the D3D orientation is kept
// between the unflipped back buffer and the flipped texture targets, and sub-rectangles land where D3D puts them.
#include "mini_test.h"
#include "stretch_rect.h"

static StretchSide whole(uint32_t w, uint32_t h, bool texture) { return {w, h, texture, false, 0, 0, 0, 0}; }
static StretchSide rect(uint32_t w, uint32_t h, bool texture, int32_t l, int32_t t, int32_t r, int32_t b) { return {w, h, texture, true, l, t, r, b}; }

MINI_TEST(StretchRect, BackBufferToTextureFlips) {
    // 640x480 back buffer (GL row 0 = D3D bottom) into a 640x480 texture target (GL row 0 = D3D top).
    const StretchBox s = stretchGLBox(whole(640, 480, false));
    const StretchBox d = stretchGLBox(whole(640, 480, true));
    EXPECT_EQ(s.x0, 0); EXPECT_EQ(s.x1, 640);
    EXPECT_EQ(s.y0, 0); EXPECT_EQ(s.y1, 480);      // D3D bottom at GL 0, D3D top at GL 480
    EXPECT_EQ(d.x0, 0); EXPECT_EQ(d.x1, 640);
    EXPECT_EQ(d.y0, 480); EXPECT_EQ(d.y1, 0);      // D3D bottom at GL 480, D3D top at GL 0: a vertical flip
}

MINI_TEST(StretchRect, TextureToTextureKeepsRows) {
    const StretchBox s = stretchGLBox(whole(640, 480, true));
    const StretchBox d = stretchGLBox(whole(160, 120, true));
    EXPECT_EQ(s.y0, 480); EXPECT_EQ(s.y1, 0);
    EXPECT_EQ(d.y0, 120); EXPECT_EQ(d.y1, 0);      // same direction on both sides: no flip, a 4x downscale
    EXPECT_EQ(d.x1, 160);
}

MINI_TEST(StretchRect, SubRectangleOnTheBackBuffer) {
    // D3D rows 10..110 of a 480-row back buffer are GL rows 370..470.
    const StretchBox s = stretchGLBox(rect(640, 480, false, 20, 10, 220, 110));
    EXPECT_EQ(s.x0, 20); EXPECT_EQ(s.x1, 220);
    EXPECT_EQ(s.y0, 370); EXPECT_EQ(s.y1, 470);
    const StretchBox d = stretchGLBox(rect(256, 256, true, 0, 16, 128, 80));
    EXPECT_EQ(d.y0, 80); EXPECT_EQ(d.y1, 16);
}

MINI_TEST(StretchRect, RectanglesOutsideTheSurfaceAreRejected) {
    EXPECT_TRUE(stretchRectValid(whole(640, 480, false)));
    EXPECT_TRUE(stretchRectValid(rect(640, 480, true, 0, 0, 640, 480)));
    EXPECT_FALSE(stretchRectValid(rect(640, 480, true, 0, 0, 641, 480)));
    EXPECT_FALSE(stretchRectValid(rect(640, 480, true, 10, 10, 10, 20)));
    EXPECT_FALSE(stretchRectValid(rect(640, 480, true, -1, 0, 10, 20)));
}

MINI_TEST_MAIN()
