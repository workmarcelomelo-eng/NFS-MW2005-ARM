#pragma once
// Most Wanted's own detail presets, as the registry values a second start of the game on a PC finds
// (HKLM\Software\EA Games\Need for Speed Most Wanted). With "FirstTime" there the game reads its options
// (sub_006C1C00) instead of detecting the graphics card (sub_006DF8F0), which gives level 1 here.
// The values are the table in sub_006C1990 for g_PerformanceLevel 1, 2 and 3, with what the game's check of the
// card leaves on this renderer (motion blur and over-bright off, visual treatment on).
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

// The level to use: NFSMW_GRAPHICS, or 1 when it is not set. 0 = let the game detect the card.
inline int graphicsLevel(const char* setting) { return setting && *setting ? std::atoi(setting) : 1; }

// Reflections apart from the level: NFSMW_REFLECTION=0 off, 1 on (also when not set). In the game's own table only
// level 3 has them: the live reflection on the car and the wet road.
// 2 is off with the game's black paint (car_unlit.h).
inline bool reflectionsOn(const char* setting) { return !(setting && (*setting == '0' || *setting == '2')); }

inline std::vector<std::pair<const char*, int>> graphicsLevelOptions(int level, bool reflections) {
    if (level < 1 || level > 3) return {};
    const int third = level >= 3 ? 1 : 0, reflection = reflections ? 1 : 0;
    return {
        {"FirstTime", 0},
        {"g_PerformanceLevel", level},
        {"g_RacingResolution", 0},
        {"g_WorldLodLevel", level - 1},
        {"g_CarLodLevel", 0},
        {"g_CarEnvironmentMapEnable", reflection},
        {"g_CarEnvironmentMapUpdateData", 0},
        {"g_RoadReflectionEnable", reflection},
        {"g_TextureFiltering", third},
        {"g_ParticleSystemEnable", 1},
        {"g_RainEnable", 1},
        {"g_ShadowDetail", 0},
        {"g_FSAALevel", 0},
        {"g_VSyncOn", 0},
        {"g_MotionBlurEnable", 0},
        {"g_OverBrightEnable", 0},
        {"g_VisualTreatment", 1},
    };
}

// The game's own advanced video screen, one setting each (the settings menu's second page). Not set or empty: what the
// level and NFSMW_REFLECTION say. The ranges are the game's. Its other entries do nothing in the port: anti-aliasing and
// over-bright (the game turns them off), vsync (always on) and resolution (NFSMW_RENDER). Shadow detail is left out: above
// 0 the game compares with a depth texture, which the port does not have, and the whole scene comes out in shadow.
struct AdvancedOption { const char* setting; const char* option; int most; };
constexpr AdvancedOption kAdvancedOptions[] = {
    {"NFSMW_TEXTURE_FILTER", "g_TextureFiltering", 2},
    {"NFSMW_WORLD_DETAIL", "g_WorldLodLevel", 3},
    {"NFSMW_ROAD_REFLECTION", "g_RoadReflectionEnable", 3},
    {"NFSMW_CAR_DETAIL", "g_CarLodLevel", 1},
    {"NFSMW_CAR_REFLECTION_DETAIL", "g_CarEnvironmentMapUpdateData", 1},
    {"NFSMW_CAR_REFLECTION_RATE", "g_CarEnvironmentMapEnable", 3},
    {"NFSMW_RAIN", "g_RainEnable", 1},
    {"NFSMW_VISUAL_TREATMENT", "g_VisualTreatment", 1},
    {"NFSMW_MOTION_BLUR", "g_MotionBlurEnable", 1},      // off in every level
};

// get(name): the setting's text, or nullptr (std::getenv in the game).
template<class Get>
std::vector<std::pair<const char*, int>> withAdvancedOptions(std::vector<std::pair<const char*, int>> options, Get&& get) {
    for (const AdvancedOption& a : kAdvancedOptions) {
        const char* text = get(a.setting);
        if (!text || text[0] < '0' || text[0] > '0' + a.most || text[1]) continue;
        for (auto& option : options) if (!std::strcmp(option.first, a.option)) option.second = text[0] - '0';
    }
    return options;
}
