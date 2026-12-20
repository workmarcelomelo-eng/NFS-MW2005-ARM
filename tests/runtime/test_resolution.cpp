// Logical render size (1280x720) and the SDL video driver choice (Task 4 step 3, Task 5 Wayland test).
#include "mini_test.h"
#include "guest_resolution.h"

#include <string>
#include "video_driver.h"

MINI_TEST(Resolution, IsLandscape1280x720) {
    EXPECT_EQ(kGuestResolution.width, 1280u);
    EXPECT_EQ(kGuestResolution.height, 720u);
    EXPECT_TRUE(kGuestResolution.width > kGuestResolution.height);
}

MINI_TEST(Resolution, CMacrosMatchStruct) {
    EXPECT_EQ(static_cast<unsigned>(GUEST_RENDER_WIDTH), kGuestResolution.width);
    EXPECT_EQ(static_cast<unsigned>(GUEST_RENDER_HEIGHT), kGuestResolution.height);
}

MINI_TEST(Resolution, VideoDriverDefaultsToKmsdrm) {
    EXPECT_TRUE(std::string(resolve_video_driver(nullptr)) == "kmsdrm");
    EXPECT_TRUE(std::string(resolve_video_driver("")) == "kmsdrm");
}

MINI_TEST(Resolution, VideoDriverCanBeSelected) {
    EXPECT_TRUE(std::string(resolve_video_driver("wayland")) == "wayland");
    EXPECT_TRUE(std::string(resolve_video_driver("x11")) == "x11");
}

MINI_TEST_MAIN()
