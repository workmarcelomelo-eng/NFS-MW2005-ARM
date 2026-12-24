// The light on the car paint with the reflection off (runtime/common/car_unlit.h, graphics_level.h).
#include "mini_test.h"
#include "car_unlit.h"
#include "graphics_level.h"

MINI_TEST(CarUnlit, OnlyTheEmptyReflectionIsLit) {
    const uint32_t black = 0xFF000000u;
    for (uint32_t view = 5; view <= 10; ++view) {
        EXPECT_EQ(car_unlit_color(black, view, 0), kCarSurroundings);
        for (uint32_t live = 1; live <= 3; ++live) EXPECT_EQ(car_unlit_color(black, view, live), black);   // drawn by the game
    }
    for (uint32_t view : {0u, 1u, 2u, 3u, 4u, 11u, 0xFFFFFFFFu}) EXPECT_EQ(car_unlit_color(black, view, 0), black);
}
MINI_TEST(CarUnlit, TheLightHasNoColourAndIsOpaque) {
    EXPECT_EQ(kCarSurroundings >> 24, 0xFFu);
    EXPECT_EQ(kCarSurroundings & 0xFF, (kCarSurroundings >> 8) & 0xFF);
    EXPECT_EQ(kCarSurroundings & 0xFF, (kCarSurroundings >> 16) & 0xFF);
}
MINI_TEST(CarUnlit, BothOffChoicesTurnTheReflectionOff) {
    EXPECT_FALSE(reflectionsOn("0")); EXPECT_FALSE(reflectionsOn("2"));
    EXPECT_TRUE(reflectionsOn("1")); EXPECT_TRUE(reflectionsOn("")); EXPECT_TRUE(reflectionsOn(nullptr));
}

MINI_TEST_MAIN()
