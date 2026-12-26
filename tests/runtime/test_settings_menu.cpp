// The in-game settings menu (runtime/common/settings_menu.h): choices, navigation and the settings file.
#include "mini_test.h"
#include "settings_menu.h"
#include "graphics_level.h"
#include "durable_file.h"
#include <fcntl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
using namespace settings_menu;

static const Setting& byKey(const char* key) {
    for (const Setting& s : settings()) if (std::string(s.key) == key) return s;
    std::printf("no setting %s\n", key); std::abort();
}
static std::string readAll(const char* path) {
    std::string out; char b[256]; size_t n;
    if (FILE* f = std::fopen(path, "rb")) { while ((n = std::fread(b, 1, sizeof b, f)) > 0) out.append(b, n); std::fclose(f); }
    return out;
}

MINI_TEST(SettingsMenu, FpsCounterAndSmokeApplyAtOnce) {
    EXPECT_TRUE(byKey("NFSMW_SHOW_FPS").live);
    EXPECT_TRUE(byKey("NFSMW_SMOKE_LIGHT").live);
    EXPECT_FALSE(byKey("NFSMW_RENDER").live);
    EXPECT_FALSE(byKey("NFSMW_GRAPHICS").live);
}
MINI_TEST(SettingsMenu, FrameCapIsOffOrThirtyAndAppliesAtOnce) {
    const Setting& cap = byKey("NFSMW_FPS");
    EXPECT_TRUE(cap.live);
    EXPECT_EQ(static_cast<int>(cap.choices.size()), 2);
    EXPECT_EQ(framesPerSecond(cap, choiceIndex(cap, nullptr)), 30u);   // not set: 30 FPS, as the launcher's default
    EXPECT_EQ(framesPerSecond(cap, choiceIndex(cap, "0")), 0u);
    EXPECT_EQ(framesPerSecond(cap, choiceIndex(cap, "30")), 30u);
    EXPECT_TRUE(&settings()[kFrameCap] == &cap);           // the row the runtime applies at once
}
MINI_TEST(SettingsMenu, DistantObjectsScaleTheGamesMinimumSize) {
    const Setting& d = byKey("NFSMW_DISTANT");
    EXPECT_TRUE(d.live);
    EXPECT_TRUE(&settings()[kDistantObjects] == &d);
    EXPECT_EQ(sceneryScale(choiceIndex(d, nullptr)), 16u);    // not set: the game's own sizes
    EXPECT_EQ(sceneryScale(choiceIndex(d, "0")), 16u);
    EXPECT_EQ(sceneryScale(choiceIndex(d, "1")), 24u);        // x1.5
    EXPECT_EQ(sceneryScale(choiceIndex(d, "2")), 32u);        // x2
    EXPECT_EQ(sceneryScale(choiceIndex(d, "9")), 16u);
}
MINI_TEST(SettingsMenu, ButtonIconsApplyAtOnceAndDefaultToTheConsole) {
    const Setting& icons = byKey("NFSMW_BUTTON_ICONS");
    EXPECT_TRUE(icons.live);
    EXPECT_TRUE(&settings()[kButtonIcons] == &icons);
    EXPECT_EQ(static_cast<int>(icons.choices.size()), 4);
    EXPECT_EQ(choiceIndex(icons, nullptr), 0);
    EXPECT_EQ(choiceIndex(icons, "2"), 2);
    EXPECT_TRUE(withSetting("NFSMW_FPS=30\n", icons, "1") == "NFSMW_FPS=30\nNFSMW_BUTTON_ICONS=1\n");
}
MINI_TEST(SettingsMenu, TextsArePortugueseUnlessChosenOtherwise) {
    const Setting& t = byKey("NFSMW_TEXTS");
    EXPECT_FALSE(t.live);                                  // the game reads its texts when it opens
    EXPECT_TRUE(std::string(t.choices[choiceIndex(t, nullptr)].value) == "pt");
    EXPECT_TRUE(std::string(t.choices[choiceIndex(t, "en")].value) == "en");
}
MINI_TEST(SettingsMenu, ValueFromTheEnvironment) {
    const Setting& g = byKey("NFSMW_GRAPHICS");
    EXPECT_EQ(choiceIndex(g, "3"), 2);
    EXPECT_EQ(choiceIndex(g, nullptr), 0);      // not set: the game's default
    EXPECT_EQ(choiceIndex(g, ""), 0);
    EXPECT_EQ(choiceIndex(g, "7"), -1);         // set by hand to something the menu does not offer
    EXPECT_EQ(choiceIndex(byKey("NFSMW_REFLECTION"), nullptr), choiceIndex(byKey("NFSMW_REFLECTION"), "1"));
    EXPECT_EQ(choiceIndex(byKey("NFSMW_SMOKE_LIGHT"), nullptr), choiceIndex(byKey("NFSMW_SMOKE_LIGHT"), "0"));
}
MINI_TEST(SettingsMenu, StepWrapsAround) {
    const Setting& g = byKey("NFSMW_GRAPHICS");
    EXPECT_EQ(stepChoice(g, 0, 1), 1);
    EXPECT_EQ(stepChoice(g, 2, 1), 0);
    EXPECT_EQ(stepChoice(g, 0, -1), 2);
    EXPECT_EQ(stepChoice(g, -1, 1), 0);
}
MINI_TEST(SettingsMenu, OnlyTheLineOfTheSettingChanges) {
    const std::string in = "# Nivel: 1 a 3\n#NFSMW_GRAPHICS=9\nNFSMW_GRAPHICS=1\n\nNFSMW_GRAPHICS_X=5\nNFSMW_RENDER=1280x720\n";
    EXPECT_TRUE(withSetting(in, byKey("NFSMW_GRAPHICS"), "3") ==
                "# Nivel: 1 a 3\n#NFSMW_GRAPHICS=9\nNFSMW_GRAPHICS=3\n\nNFSMW_GRAPHICS_X=5\nNFSMW_RENDER=1280x720\n");
}
MINI_TEST(SettingsMenu, EveryRepeatedLineChangesAndLineEndingsStay) {
    EXPECT_TRUE(withSetting("NFSMW_GRAPHICS=1\r\nA=2\r\nNFSMW_GRAPHICS=2", byKey("NFSMW_GRAPHICS"), "3") ==
                "NFSMW_GRAPHICS=3\r\nA=2\r\nNFSMW_GRAPHICS=3");
}
MINI_TEST(SettingsMenu, TheOtherNameOfASettingIsKept) {
    EXPECT_TRUE(withSetting("NFSMW_RENDER=1280x720\n", byKey("NFSMW_RENDER"), "960x540") == "NFSMW_RENDER=960x540\n");
}
MINI_TEST(SettingsMenu, MissingSettingIsAppended) {
    EXPECT_TRUE(withSetting("A=1", byKey("NFSMW_SHOW_FPS"), "1") == "A=1\nNFSMW_SHOW_FPS=1\n");
    EXPECT_TRUE(withSetting("", byKey("NFSMW_SHOW_FPS"), "1") == "NFSMW_SHOW_FPS=1\n");
}
MINI_TEST(SettingsMenu, SaveWritesTheFileAndLeavesNoTemporary) {
    const char* path = "settings_menu_test.cfg";
    FILE* f = std::fopen(path, "wb"); std::fputs("# oi\nNFSMW_SHOW_FPS=0\n", f); std::fclose(f);
    EXPECT_TRUE(saveSetting(path, byKey("NFSMW_SHOW_FPS"), "1"));
    EXPECT_TRUE(readAll(path) == "# oi\nNFSMW_SHOW_FPS=1\n");
    EXPECT_TRUE(std::fopen("settings_menu_test.cfg.novo", "rb") == nullptr);
    std::remove(path);
    EXPECT_FALSE(saveSetting("no_such_folder/x.cfg", byKey("NFSMW_SHOW_FPS"), "1"));
}
MINI_TEST(SettingsMenu, AccentsSplitIntoLetterAndMark) {
    const char* p = "aç\xC3\xA3o";
    Glyph g;
    EXPECT_TRUE(nextGlyph(p, g) && g.letter == 'a' && g.mark == 0);
    EXPECT_TRUE(nextGlyph(p, g) && g.letter == 'c' && g.mark == ',');
    EXPECT_TRUE(nextGlyph(p, g) && g.letter == 'a' && g.mark == '~');
    EXPECT_TRUE(nextGlyph(p, g) && g.letter == 'o' && g.mark == 0);
    EXPECT_FALSE(nextGlyph(p, g));
    for (const Setting& s : settings()) {       // every label can be drawn
        for (const char* q = s.label; nextGlyph(q, g);) EXPECT_TRUE(g.letter != '?');
        for (const Choice& c : s.choices) for (const char* q = c.label; nextGlyph(q, g);) EXPECT_TRUE(g.letter != '?');
    }
}
MINI_TEST(SettingsMenu, AdvancedPageOffersWhatTheGameTakes) {
    // First the port's own that lighten the game, then the ones of the game's screen.
    const char* own[] = {"NFSMW_SMOKE_LIGHT", "NFSMW_DISTANT", "NFSMW_REFLECTION"};
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(std::string(settings()[pageRows(kAdvancedPage)[i]].key) == own[i]);
    int found = 0;
    for (size_t row = 3; row < pageRows(kAdvancedPage).size(); ++row) {
        const int i = pageRows(kAdvancedPage)[row];
        if (isLink(i)) continue;
        const Setting& s = settings()[i];
        EXPECT_FALSE(s.live);
        EXPECT_TRUE(std::string(s.choices[0].value).empty());   // first choice: what the level says
        for (const AdvancedOption& a : kAdvancedOptions) if (std::string(a.setting) == s.key) {
            ++found;
            EXPECT_EQ(static_cast<int>(s.choices.size()), a.most + 2);
            EXPECT_TRUE(std::to_string(a.most) == s.choices.back().value);
        }
    }
    EXPECT_EQ(found, static_cast<int>(pageRows(kAdvancedPage).size()) - 4);
}
MINI_TEST(SettingsMenu, EverySettingIsOnOnePageAndThePagesLeadToEachOther) {
    size_t rows = 0, links = 0;
    for (int page = 0; page < kPages; ++page) for (int r : pageRows(page)) { ++rows; if (isLink(r)) ++links; }
    EXPECT_EQ(rows, settings().size() + links);
    EXPECT_EQ(links, 4u);
    for (int page = 1; page < kPages; ++page) {
        const auto& main = pageRows(kMainPage);
        EXPECT_TRUE(std::count(main.begin(), main.end(), linkTo(page)) == 1);
        EXPECT_EQ(linkedPage(pageRows(page).back()), static_cast<int>(kMainPage));
    }
    EXPECT_TRUE(settings().size() <= static_cast<size_t>(kMaxSettings));
    EXPECT_EQ(pageRows(kMainPage)[0], static_cast<int>(kFpsCounter));
    EXPECT_EQ(pageRows(kMainPage)[1], static_cast<int>(kFrameCap));
}
MINI_TEST(SettingsMenu, RowsWrapWithinThePage) {
    openPage(kAdvancedPage);
    moveRow(-1);
    EXPECT_EQ(currentSetting(), linkTo(kMainPage));
    moveRow(1);
    EXPECT_EQ(currentSetting(), pageRows(kAdvancedPage)[0]);
    openPage(kMainPage);
    EXPECT_EQ(currentSetting(), static_cast<int>(kFpsCounter));
}
MINI_TEST(SettingsMenu, ComingBackLandsOnTheEntryThatLedAway) {
    state().visible = true;
    for (int page = 1; page < kPages; ++page) {
        openPage(page); openPage(kMainPage);
        EXPECT_EQ(currentSetting(), linkTo(page));
    }
    state().visible = false; openPage(kMainPage);
}
MINI_TEST(SettingsMenu, ColoursApplyAtOnceAndStartModern) {
    const char* keys[] = {"NFSMW_COLORS", "NFSMW_LIGHTS", "NFSMW_TEMPERATURE", "NFSMW_SATURATION", "NFSMW_CONTRAST", "NFSMW_BRIGHTNESS"};
    for (int i = 0; i < 6; ++i) {
        const Setting& s = settings()[kColors + i];
        EXPECT_TRUE(std::string(s.key) == keys[i]);
        EXPECT_TRUE(s.live);
        if (i > 1) EXPECT_TRUE(std::string(s.choices[choiceIndex(s, nullptr)].value) == "0");   // in the middle
    }
    const auto same = [](const picture_look::Values& a, const picture_look::Values& b) { return !std::memcmp(&a, &b, sizeof a); };
    EXPECT_TRUE(same(pictureLook(), picture_look::values(picture_look::kModern, 1, 0, 0, 0, 0)));
    state().value[kColors] = 0; state().value[kLights] = 0;
    const picture_look::Values game = pictureLook();       // the game's own colours: every factor leaves them as they are
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(game.tint[i] == 1.0f && game.gain[i] == 1.0f && game.shadow[i] == 0.0f);
    EXPECT_TRUE(game.bloom == 1.0f && game.desaturation == 1.0f && game.warm == 0.0f && game.knee == 8.0f);
    EXPECT_TRUE(game.saturation == 1.0f && game.contrast == 0.0f);
    state().value[kTemperature] = 4;
    EXPECT_TRUE(pictureLook().gain[0] > 1.0f && pictureLook().gain[2] < 1.0f);   // hotter: more red, less blue
    state().value[kTemperature] = -1;                      // set by hand to something else
    EXPECT_TRUE(same(pictureLook(), game));
    state().value[kColors] = 1; state().value[kLights] = 1; state().value[kTemperature] = 2;
}
// The shader's bend of the highlights, with every choice of the menu: it rises, ends near white, and no step of it leaves
// what the GPU's 16-bit floats hold (65504).
MINI_TEST(SettingsMenu, HighlightsRiseSmoothlyWithEveryChoice) {
    for (int palette = 0; palette < 4; ++palette) for (int lights = 0; lights < 3; ++lights) {
        const picture_look::Values v = picture_look::values(palette, lights, 0, 0, 0, 0);
        float last = 0.0f;
        for (float top = 0.004f; top < 5.0f; top += 0.01f) {
            const float over = std::max(top - v.knee, 0.0f) * (1.0f / (1.001f - v.knee));
            const float bent = std::min(top, v.knee) * (1.0f + over) + (1.001f - v.knee) * over * (1.0f + over * v.white);
            EXPECT_TRUE(bent < 1000.0f);
            const float y = bent / (1.0f + over);
            EXPECT_TRUE(y >= last);
            if (lights == 0 || top < v.knee) EXPECT_TRUE(std::fabs(y - top) < 0.001f);   // left alone
            else if (top < 1.8f) EXPECT_TRUE(y < 1.0f);                                  // still shows a shape
            last = y;
        }
    }
}
MINI_TEST(SettingsMenu, OnlyWhatServesThePlayerIsOnTheMenu) {
    EXPECT_EQ(settings().size(), 27u);
    for (const char* fileOnly : {"NFSMW_PACE", "NFSMW_GL_THREAD", "NFSMW_SOUND_PARALLEL", "NFSMW_MOTION_BLUR",
                                 "NFSMW_VISUAL_TREATMENT", "NFSMW_CAR_REFLECTION_DETAIL", "NFSMW_CAR_REFLECTION_RATE", "NFSMW_CAR_SHADOW", "NFSMW_DARK_LIGHT", "NFSMW_SHARP_VINYLS"})
        for (const Setting& s : settings()) EXPECT_FALSE(std::string(s.key) == fileOnly);
    EXPECT_EQ(static_cast<int>(byKey("NFSMW_CAR_SHINE").page), static_cast<int>(kPicturePage));
    EXPECT_EQ(static_cast<int>(byKey("NFSMW_TEXTS").page), static_cast<int>(kMainPage));
}
// What look_dark does to a brightness: dark parts gain, none passes one that was brighter, black and bright ones stay.
MINI_TEST(SettingsMenu, TheDarkPartsGainLightAndKeepTheirOrder) {
    float last = -1;
    for (float m = 0; m < 1.2f; m += 0.005f) {
        const float dark = std::max(1 - m / picture_look::kDarkEnd, 0.0f), y = m * (1 + picture_look::kDarkLift * dark * dark);
        EXPECT_TRUE(y > last && y >= m);
        if (m > picture_look::kDarkEnd) EXPECT_TRUE(y == m);
        last = y;
    }
}
MINI_TEST(SettingsMenu, AntialiasingIsAskedInSamples) {
    EXPECT_TRUE(&settings()[kAntialias] == &byKey("NFSMW_ANTIALIAS"));
    EXPECT_TRUE(settings()[kAntialias].live);
    const int before = state().value[kAntialias];
    const int samples[] = {0, 2, 4};
    for (int i = 0; i < 3; ++i) { state().value[kAntialias] = i; EXPECT_EQ(antialiasSamples(), samples[i]); }
    state().value[kAntialias] = -1;                        // set by hand to something else
    EXPECT_EQ(antialiasSamples(), samples[settings()[kAntialias].byDefault]);
    state().value[kAntialias] = before;
}
MINI_TEST(SettingsMenu, DynamicResolutionGoesDownToTheChosenPercent) {
    EXPECT_TRUE(&settings()[kDynamicRes] == &byKey("NFSMW_DYNAMIC_RES"));
    EXPECT_TRUE(&settings()[kDynamicResMin] == &byKey("NFSMW_DYNAMIC_RES_MIN"));
    EXPECT_TRUE(settings()[kDynamicRes].live && settings()[kDynamicResMin].live);
    const int on = state().value[kDynamicRes], least = state().value[kDynamicResMin];
    EXPECT_EQ(largestSceneCut(), 25);                      // not set: on, down to 75%
    EXPECT_EQ(settings()[kDynamicResMin].choices.size(), 10u);
    for (int i = 0; i < 10; ++i) { state().value[kDynamicResMin] = i; EXPECT_EQ(largestSceneCut(), 5 * (i + 1)); }   // 95% to 50%
    state().value[kDynamicResMin] = -1;                    // set by hand to something else
    EXPECT_EQ(largestSceneCut(), 25);
    state().value[kDynamicRes] = 0; EXPECT_EQ(largestSceneCut(), 0);
    state().value[kDynamicRes] = on; state().value[kDynamicResMin] = least;
}
MINI_TEST(SettingsMenu, EdgeBlurGrowsWithSpeedAndIsNeverThereWhenSlow) {
    EXPECT_TRUE(&settings()[kEdgeBlur] == &byKey("NFSMW_EDGE_BLUR") && settings()[kEdgeBlur].live);
    EXPECT_EQ(picture_look::values(1, 1, 0, 0, 0, 0).edges, 0.0f);
    for (float v : {-60.0f, 0.0f, 10.0f}) EXPECT_EQ(picture_look::edgeBlur(v, 2), 0.0f);
    EXPECT_EQ(picture_look::edgeBlur(60, 0), 0.0f);
    EXPECT_TRUE(picture_look::edgeBlur(20, 1) > 0.015f && picture_look::edgeBlur(40, 1) > picture_look::edgeBlur(20, 1) && picture_look::edgeBlur(40, 2) > picture_look::edgeBlur(40, 1));
    EXPECT_EQ(picture_look::edgeBlur(200, 1), picture_look::kBlurReach[1]);
}
MINI_TEST(SettingsMenu, RoadFilterIsLive) {
    EXPECT_TRUE(&settings()[kRoadFilter] == &byKey("NFSMW_ROAD_FILTER") && settings()[kRoadFilter].live);
    const int was = state().value[kRoadFilter], wanted[] = {1, 2, 4, 8};
    for (int i = 0; i < 4; ++i) { state().value[kRoadFilter] = i; EXPECT_EQ(roadFilter(), wanted[i]); }
    state().value[kRoadFilter] = -1; EXPECT_EQ(roadFilter(), wanted[settings()[kRoadFilter].byDefault]);
    state().value[kRoadFilter] = was;
}
MINI_TEST(SettingsMenu, OneSettingForTheCarsShadow) {
    const Setting& s = byKey("NFSMW_CAR_SHADOW_TONE");
    EXPECT_TRUE(s.live);
    EXPECT_TRUE(&settings()[kCarShadow] == &s);
    EXPECT_EQ(carShadowTone(choiceIndex(s, nullptr)), 2);
    EXPECT_EQ(carShadowTone(choiceIndex(s, "original")), -1);     // the game's own, pavement over it and all
    for (int tone = 0; tone < 4; ++tone) EXPECT_EQ(carShadowTone(choiceIndex(s, std::to_string(tone).c_str())), tone);
    EXPECT_EQ(carShadowTone(choiceIndex(s, "9")), 2);             // set by hand to something else
}
MINI_TEST(SettingsMenu, TheConsolesOwnSizeIsOffered) {
    EXPECT_EQ(resolutions(nullptr).size(), 4u);
    EXPECT_EQ(resolutions("").size(), 4u);
    EXPECT_EQ(resolutions("640x480").size(), 4u);                 // there already
    EXPECT_EQ(resolutions("banana").size(), 4u);
    const std::vector<Choice> r = resolutions("960x720");
    EXPECT_EQ(r.size(), 5u);
    EXPECT_TRUE(std::string(r[0].value) == "960x720");
}
MINI_TEST(SettingsMenu, SettingsOfTheFileOnly) {
    unsetenv("NFSMW_TEST_X"); EXPECT_TRUE(fileSetting("NFSMW_TEST_X", true)); EXPECT_FALSE(fileSetting("NFSMW_TEST_X", false));
    setenv("NFSMW_TEST_X", "", 1); EXPECT_TRUE(fileSetting("NFSMW_TEST_X", true));
    setenv("NFSMW_TEST_X", "0", 1); EXPECT_FALSE(fileSetting("NFSMW_TEST_X", true));
    setenv("NFSMW_TEST_X", "1", 1); EXPECT_TRUE(fileSetting("NFSMW_TEST_X", false));
}
MINI_TEST(SettingsMenu, EmptyValueGoesBackToTheLevel) {
    EXPECT_TRUE(withSetting("NFSMW_RAIN=0\n", byKey("NFSMW_RAIN"), "") == "NFSMW_RAIN=\n");
}
MINI_TEST(DurableFile, OnlyFilesOpenedForWritingAreFlushed) {
    const char* path = "durable_test.bin";
    int w = ::open(path, O_CREAT | O_RDWR, 0600), r = ::open(path, O_RDONLY);
    EXPECT_TRUE(openForWriting(w));
    EXPECT_FALSE(openForWriting(r));
    EXPECT_FALSE(openForWriting(-1));
    EXPECT_TRUE(flushToCard(w));
    ::close(w); ::close(r); std::remove(path);
}
MINI_TEST_MAIN()
