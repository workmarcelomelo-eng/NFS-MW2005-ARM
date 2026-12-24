// The game's own detail presets as registry values (runtime/common/graphics_level.h), from sub_006C1990 of speed.exe.
#include "mini_test.h"
#include "graphics_level.h"
#include <string>

static int value(int level, const char* name, bool reflections = false) {
    for (const auto& v : graphicsLevelOptions(level, reflections)) if (std::string(v.first) == name) return v.second;
    return -1;
}

MINI_TEST(GraphicsLevel, LevelOneIsTheLowestDetail) {
    for (const char* n : {"g_CarEnvironmentMapEnable", "g_RoadReflectionEnable", "g_WorldLodLevel", "g_CarLodLevel", "g_OverBrightEnable",
                          "g_FSAALevel", "g_TextureFiltering", "g_ShadowDetail"}) EXPECT_EQ(value(1, n), 0);
    EXPECT_EQ(value(1, "g_ParticleSystemEnable"), 1);
    EXPECT_EQ(value(1, "g_RainEnable"), 1);
}
MINI_TEST(GraphicsLevel, LevelTwoRaisesTheWorldOnly) {
    EXPECT_EQ(value(2, "g_WorldLodLevel"), 1);
    EXPECT_EQ(value(2, "g_RoadReflectionEnable"), 0);
}
MINI_TEST(GraphicsLevel, LevelThreeAddsFiltering) {
    EXPECT_EQ(value(3, "g_WorldLodLevel"), 2);
    EXPECT_EQ(value(3, "g_TextureFiltering"), 1);
    EXPECT_EQ(value(3, "g_ShadowDetail"), 0);
    EXPECT_EQ(value(3, "g_PerformanceLevel"), 3);
}
MINI_TEST(GraphicsLevel, EveryLevelKeepsTheRaceResolutionAndSkipsDetection) {
    for (int l = 1; l <= 3; ++l) { EXPECT_EQ(value(l, "g_RacingResolution"), 0); EXPECT_EQ(value(l, "FirstTime"), 0); }
}
MINI_TEST(GraphicsLevel, OutOfRangeIsOff) {
    EXPECT_TRUE(graphicsLevelOptions(0, true).empty());
    EXPECT_TRUE(graphicsLevelOptions(4, true).empty());
}
MINI_TEST(GraphicsLevel, DefaultIsOne) {
    EXPECT_EQ(graphicsLevel(nullptr), 1);
    EXPECT_EQ(graphicsLevel(""), 1);
    EXPECT_EQ(graphicsLevel("3"), 3);
    EXPECT_EQ(graphicsLevel("0"), 0);
}
MINI_TEST(GraphicsLevel, ReflectionsAreSetApartFromTheLevel) {
    for (int l = 1; l <= 3; ++l)
        for (const char* n : {"g_CarEnvironmentMapEnable", "g_RoadReflectionEnable"}) {
            EXPECT_EQ(value(l, n, true), 1);
            EXPECT_EQ(value(l, n, false), 0);
        }
    EXPECT_EQ(value(1, "g_WorldLodLevel", true), 0);
    EXPECT_TRUE(reflectionsOn(nullptr));
    EXPECT_TRUE(reflectionsOn("1"));
    EXPECT_FALSE(reflectionsOn("0"));
}
MINI_TEST(GraphicsLevel, MotionBlurIsOffUnlessAskedFor) {
    for (int l = 1; l <= 3; ++l) EXPECT_EQ(value(l, "g_MotionBlurEnable", true), 0);
    auto on = [](const char* name) -> const char* { return std::string(name) == "NFSMW_MOTION_BLUR" ? "1" : nullptr; };
    int blur = -1;
    for (const auto& o : withAdvancedOptions(graphicsLevelOptions(1, true), on)) if (std::string(o.first) == "g_MotionBlurEnable") blur = o.second;
    EXPECT_EQ(blur, 1);
}
MINI_TEST(GraphicsLevel, AdvancedOptionsWinOverTheLevel) {
    auto set = [](const char* name) -> const char* {
        const std::string n = name;
        return n == "NFSMW_TEXTURE_FILTER" ? "2" : n == "NFSMW_SHADOW_DETAIL" ? "2" : n == "NFSMW_ROAD_REFLECTION" ? "0" : n == "NFSMW_WORLD_DETAIL" ? "" :
               n == "NFSMW_RAIN" ? "7" : n == "NFSMW_CAR_DETAIL" ? "x" : nullptr;
    };
    const auto options = withAdvancedOptions(graphicsLevelOptions(3, true), set);
    auto at = [&](const char* name) { for (const auto& o : options) if (std::string(o.first) == name) return o.second; return -1; };
    EXPECT_EQ(at("g_TextureFiltering"), 2);
    EXPECT_EQ(at("g_ShadowDetail"), 0);       // not offered: everything would be in shadow
    EXPECT_EQ(at("g_RoadReflectionEnable"), 0);
    EXPECT_EQ(at("g_WorldLodLevel"), 2);      // empty: the level's
    EXPECT_EQ(at("g_RainEnable"), 1);         // out of range: the level's
    EXPECT_EQ(at("g_CarLodLevel"), 0);        // not a number: the level's
    EXPECT_EQ(options.size(), graphicsLevelOptions(3, true).size());
    EXPECT_TRUE(withAdvancedOptions({}, set).empty());
}
MINI_TEST_MAIN()
