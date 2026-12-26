// The button icons shown in place of the game's keyboard keys (runtime/common/button_icons.h): the button an icon
// names must press the key the game drew.
#include "mini_test.h"
#include "button_icons.h"
#include "sdl_gamepad.h"

#include <array>
#include <cstdlib>
#include <string>
using namespace button_icons;

namespace {
// The keys the SDL buttons send, pressed together.
std::array<bool, 256> press(std::initializer_list<int> buttons, bool driving, bool paused) {
    SdlGamepad pad;
    std::array<bool, 256> down{};
    auto set = [&](unsigned scan, bool d) { down[scan] = d; };
    pad.refresh(driving, set);
    pad.setGamePaused(paused, set);
    for (int b : buttons) pad.button(static_cast<uint8_t>(b), true, driving, set);
    return down;
}
int buttonOf(int art) {   // the console set: by the letter printed on the RG52 Mini
    switch (art) {
    case kB: return SDL_CONTROLLER_BUTTON_A;   // bottom
    case kA: return SDL_CONTROLLER_BUTTON_B;   // right
    case kX: return SDL_CONTROLLER_BUTTON_Y;   // top
    case kY: return SDL_CONTROLLER_BUTTON_X;   // left
    case kL1: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
    case kR1: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    case kL3: return SDL_CONTROLLER_BUTTON_LEFTSTICK;
    case kStart: return SDL_CONTROLLER_BUTTON_START;
    case kDpadUp: return SDL_CONTROLLER_BUTTON_DPAD_UP;
    case kDpadLeft: return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    default: return -1;
    }
}
struct Expected { Key key; int scan; };
const Expected kSingle[] = {{kKeyEnter, 0x1c}, {kKeyEsc, 0x01}, {kKeyEscFrench, 0x01}, {kKey1, 0x02}, {kKey2, 0x03},
                            {kKey3, 0x04}, {kKey4, 0x05}, {kKeyM, 0x32}, {kKeyT, 0x14}};
}  // namespace

MINI_TEST(ButtonIcons, TheButtonShownPressesTheKeyTheGameDrew) {
    for (int mode = 0; mode < 3; ++mode) {
        const bool driving = mode > 0, paused = mode == 2;
        for (const Expected& e : kSingle) {
            const Icon icon = iconFor(e.key, kConsole, driving, paused);
            if (icon.art[0] < 0) { EXPECT_TRUE(driving); continue; }   // no button for it there: the key stays
            const int button = buttonOf(icon.art[0]);
            EXPECT_TRUE(button >= 0);
            EXPECT_TRUE(press({button}, driving, paused)[e.scan]);
        }
        EXPECT_TRUE(iconFor(kKeyEnter, kConsole, driving, paused).art[0] >= 0);
        EXPECT_TRUE(iconFor(kKeyEsc, kConsole, driving, paused).art[0] >= 0);
    }
    EXPECT_EQ(iconFor(kKeyEnter, kConsole, true, false).art[0], static_cast<int>(kDpadUp));
    EXPECT_EQ(iconFor(kKeyEsc, kConsole, true, false).art[0], static_cast<int>(kStart));
}
MINI_TEST(ButtonIcons, ZoomKeysAreTheTriggers) {
    const Icon icon = iconFor(kKeys90, kConsole, false, false);
    EXPECT_EQ(icon.art[0], static_cast<int>(kL2));
    EXPECT_EQ(icon.art[1], static_cast<int>(kR2));
    SdlGamepad pad;
    std::array<bool, 256> down{};
    auto set = [&](unsigned scan, bool d) { down[scan] = d; };
    pad.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767, false, set);
    EXPECT_TRUE(down[0x0a]);
    pad.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767, false, set);
    EXPECT_TRUE(down[0x0b]);
}
MINI_TEST(ButtonIcons, SetsShareThePositions) {
    EXPECT_EQ(iconFor(kKeyEnter, kXbox, false, false).art[0], static_cast<int>(kA));
    EXPECT_EQ(iconFor(kKeyEsc, kXbox, false, false).art[0], static_cast<int>(kB));
    EXPECT_EQ(iconFor(kKey1, kXbox, false, false).art[0], static_cast<int>(kY));
    EXPECT_EQ(iconFor(kKey2, kXbox, false, false).art[0], static_cast<int>(kX));
    EXPECT_EQ(iconFor(kKeyEnter, kPlayStation, false, false).art[0], static_cast<int>(kCross));
    EXPECT_EQ(iconFor(kKeyEsc, kPlayStation, false, false).art[0], static_cast<int>(kCircle));
    EXPECT_EQ(iconFor(kKey1, kPlayStation, false, false).art[0], static_cast<int>(kTriangle));
    EXPECT_EQ(iconFor(kKey2, kPlayStation, false, false).art[0], static_cast<int>(kSquare));
}
MINI_TEST(ButtonIcons, KeyboardSetAndUnknownImagesStayAsTheyAre) {
    for (int k = kNoKey; k < kKeyCount; ++k) EXPECT_TRUE(compose(static_cast<Key>(k), kKeyboard, false, false).empty());
    EXPECT_TRUE(compose(kNoKey, kConsole, false, false).empty());
}
MINI_TEST(ButtonIcons, EveryKeyHasAPictureInTheMenus) {
    for (int style : {kConsole, kXbox, kPlayStation})
        for (int k = kNoKey + 1; k < kKeyCount; ++k) {
            const Key key = static_cast<Key>(k);
            const std::vector<uint8_t> px = compose(key, static_cast<Style>(style), false, false);
            EXPECT_EQ(px.size(), static_cast<size_t>(iconWidth(key)) * kIconH * 4);
            size_t opaque = 0;
            for (size_t i = 3; i < px.size(); i += 4) opaque += px[i] == 255;
            EXPECT_TRUE(opaque > 200);
        }
}
MINI_TEST(ButtonIcons, OnlyTheExactImagesAreRecognised) {
    std::vector<uint8_t> bytes(2048, 0);
    EXPECT_EQ(static_cast<int>(identify(32, 32, bytes.data(), 1024)), static_cast<int>(kNoKey));
    EXPECT_EQ(static_cast<int>(identify(64, 32, bytes.data(), 2048)), static_cast<int>(kNoKey));
    EXPECT_EQ(static_cast<int>(identify(64, 64, bytes.data(), 2048)), static_cast<int>(kNoKey));
    EXPECT_EQ(static_cast<int>(identify(32, 32, bytes.data(), 100)), static_cast<int>(kNoKey));
    // The key images themselves, dumped from the player's own game files (NFSMW_KEY_IMAGES: folder of <key>.dxt).
    const char* dir = std::getenv("NFSMW_KEY_IMAGES");
    if (!dir) { std::printf("  (NFSMW_KEY_IMAGES not set: game images not checked)\n"); return; }
    const char* names[] = {"", "ENTER", "ESC", "ESC_FR", "1", "2", "3", "4", "M", "Q", "T", "LTGT", "UPDOWN", "ARROWS"};
    for (int k = kNoKey + 1; k < kKeyCount; ++k) {
        FILE* f = std::fopen((std::string(dir) + "/" + names[k] + ".dxt").c_str(), "rb");
        EXPECT_TRUE(f != nullptr);
        if (!f) continue;
        const size_t n = std::fread(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
        EXPECT_EQ(static_cast<int>(identify(static_cast<uint32_t>(n / 32), 32, bytes.data(), n)), k);
    }
}
MINI_TEST(ButtonIcons, HintsNameTheButtonOfTheSet) {
    EXPECT_EQ(std::string(name(kBottom, kConsole)), std::string("B"));
    EXPECT_EQ(std::string(name(kRight, kConsole)), std::string("A"));
    EXPECT_EQ(std::string(name(kRight, kKeyboard)), std::string("A"));   // no letters of its own: the console's
    EXPECT_EQ(std::string(name(kRight, kXbox)), std::string("B"));
    EXPECT_EQ(std::string(name(kTop, kXbox)), std::string("Y"));
}
MINI_TEST(ButtonIcons, TitleScreenAsksForTheAcceptButton) {
    EXPECT_EQ(titlePrompt("CLICK to continue", kConsole), std::string("Press B to continue"));
    EXPECT_EQ(titlePrompt("CLICK to continue", kXbox), std::string("Press A to continue"));
    EXPECT_EQ(titlePrompt("CLICK to continue", kPlayStation), std::string("Press X to continue"));
    EXPECT_EQ(titlePrompt("CLICK to continue", kKeyboard), std::string("CLICK to continue"));
    EXPECT_EQ(titlePrompt("Haz CLICK para continuar", kConsole), std::string("Pulsa B para continuar"));
    EXPECT_EQ(titlePrompt("CLIQUE para continuar", kConsole), std::string("Aperte B para continuar"));
    EXPECT_EQ(titlePrompt("CLIQUE para continuar", kKeyboard), std::string("CLIQUE para continuar"));
    EXPECT_EQ(titlePrompt("text of a mod", kConsole), std::string("text of a mod"));
}
MINI_TEST(ButtonIcons, TitleScreenNamesWhoMadeThePort) {   // a second line under the prompt, in capitals
    EXPECT_EQ(titleSigned("Aperte B para continuar", "workmarcelomelo-eng"), std::string("Aperte B para continuar^BY WORKMARCELOMELO-ENG"));
}

MINI_TEST_MAIN()
