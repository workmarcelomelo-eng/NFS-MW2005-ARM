// Guest back buffer chosen by the host: the panel's 1280x720 by default, NFSMW_ASPECT / NFSMW_RENDER still work,
// and the present path pillarboxes a 4:3 one into the 1280x720 output (fitAspectRect).
#include "mini_test.h"
#include "render_size.h"

MINI_TEST(RenderSize, DefaultIsThePanelSize) {
    const GuestResolution r = chooseRenderSize(nullptr, nullptr, nullptr);
    EXPECT_EQ(r.width, 1280u);
    EXPECT_EQ(r.height, 720u);
}

MINI_TEST(RenderSize, OutputIs1280x720) {
    EXPECT_EQ(kGuestResolution.width, 1280u);
    EXPECT_EQ(kGuestResolution.height, 720u);
}

MINI_TEST(RenderSize, Aspect43KeepsBackBuffer640x480) {
    const GuestResolution r = chooseRenderSize("4:3", nullptr, nullptr);
    EXPECT_EQ(r.width, 640u);
    EXPECT_EQ(r.height, 480u);
    const GuestResolution r2 = chooseRenderSize("43", nullptr, nullptr);
    EXPECT_EQ(r2.width, 640u);
    EXPECT_EQ(r2.height, 480u);
}

MINI_TEST(RenderSize, Pillarbox640x480In1280x720) {
    const FitRect r = fitAspectRect(640, 480, 1280, 720);
    EXPECT_EQ(r.x, 160u);
    EXPECT_EQ(r.y, 0u);
    EXPECT_EQ(r.w, 960u);
    EXPECT_EQ(r.h, 720u);
    // Same size: no bars.
    const FitRect same = fitAspectRect(640, 480, 640, 480);
    EXPECT_EQ(same.x, 0u);
    EXPECT_EQ(same.w, 640u);
    EXPECT_EQ(same.h, 480u);
    // Taller output: letterbox top and bottom.
    const FitRect tall = fitAspectRect(640, 480, 640, 960);
    EXPECT_EQ(tall.x, 0u);
    EXPECT_EQ(tall.y, 240u);
    EXPECT_EQ(tall.w, 640u);
    EXPECT_EQ(tall.h, 480u);
}

MINI_TEST(RenderSize, ScaleBelowOneShrinksRender) {
    const GuestResolution r = chooseRenderSize(nullptr, "0.5", nullptr);
    EXPECT_EQ(r.width, 640u);
    EXPECT_EQ(r.height, 360u);
}

MINI_TEST(RenderSize, ExplicitRenderWinsOverAspect) {
    const GuestResolution r = chooseRenderSize("4:3", nullptr, "1024x576");
    EXPECT_EQ(r.width, 1024u);
    EXPECT_EQ(r.height, 576u);
}

MINI_TEST(RenderSize, InvalidExplicitRenderIsIgnored) {
    const GuestResolution r = chooseRenderSize(nullptr, nullptr, "100x100");
    EXPECT_EQ(r.width, 1280u);
    EXPECT_EQ(r.height, 720u);
    const GuestResolution r2 = chooseRenderSize(nullptr, nullptr, "garbage");
    EXPECT_EQ(r2.width, 1280u);
}

MINI_TEST(RenderSize, ParseRejectsOutOfRange) {
    uint32_t w = 7, h = 9;
    EXPECT_FALSE(parseRenderSize("9000x720", w, h));
    EXPECT_FALSE(parseRenderSize(nullptr, w, h));
    EXPECT_EQ(w, 7u);
    EXPECT_EQ(h, 9u);
    EXPECT_TRUE(parseRenderSize("1280x720", w, h));
    EXPECT_EQ(w, 1280u);
    EXPECT_EQ(h, 720u);
}

MINI_TEST_MAIN()
