// Gamepad to guest keys (runtime/sdl_gamepad.h): the Xbox 360 layout of the XtendedInput defaults
// (NFS_XtendedInput.default.ini) and the positional SDL mapping of the RG52 Mini pad.
#include "mini_test.h"
#include "sdl_gamepad.h"

#include <array>
#include <string>

namespace {
struct Keys {
    std::array<bool, 256> down{};
    void operator()(unsigned scan, bool d) { down[scan] = d; }
    int count() const { int n = 0; for (bool b : down) n += b; return n; }
};

// Press one SDL button alone and return the keys that are down.
Keys press(uint8_t button, bool driving) {
    SdlGamepad pad;
    Keys keys;
    pad.button(button, true, driving, keys);
    return keys;
}
Keys tilt(uint8_t axis, int16_t value, bool driving) {
    SdlGamepad pad;
    Keys keys;
    pad.axis(axis, value, driving, keys);
    return keys;
}
bool only(const Keys& k, unsigned scan) { return k.down[scan] && k.count() == 1; }
}  // namespace

MINI_TEST(GamepadMap, DrivingButtons) {
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_A, true), 0x39));               // handbrake: Space
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_B, true), 0x38));               // nitrous: Left Alt
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_X, true), 0x2d));               // the second nitrous key: X
    const Keys top = press(SDL_CONTROLLER_BUTTON_Y, true);                       // speedbreaker: Right Ctrl and G
    EXPECT_TRUE(top.down[0x9d] && top.down[0x22] && top.count() == 2);
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, true), 0x2e));   // camera: C
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, true), 0x26));    // look back: L
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_BACK, true), 0x13));            // reset: R
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_START, true), 0x01));           // pause: Escape
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_UP, true), 0x1c));         // engage event: Enter
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, true), 0x32));       // map: M
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true), 0x30));       // career status: B
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, true), 0x0f));      // SMS: Tab
}

MINI_TEST(GamepadMap, DrivingAxes) {
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767, true), 0xc8));  // gas: Up
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767, true), 0xd0));   // brake: Down
    EXPECT_EQ(tilt(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 8000, true).count(), 0);       // light touch: no gas yet
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_RIGHTY, -32768, true), 0x2a));        // shift up: Left Shift
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_RIGHTY, 32767, true), 0x1d));         // shift down: Left Ctrl
    // Steering goes through the joystick axis; the keys only near full tilt.
    SdlGamepad pad;
    Keys keys;
    pad.axis(SDL_CONTROLLER_AXIS_LEFTX, -16000, true, keys);
    EXPECT_EQ(keys.count(), 0);
    float axes[6];
    uint32_t buttons;
    int hx, hy;
    pad.padState(axes, buttons, hx, hy);
    EXPECT_TRUE(axes[0] < -0.45f && axes[0] > -0.5f);
    pad.axis(SDL_CONTROLLER_AXIS_LEFTX, -32768, true, keys);
    EXPECT_TRUE(only(keys, 0xcb));
    pad.padState(axes, buttons, hx, hy);
    EXPECT_TRUE(axes[0] < -0.99f);
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_LEFTX, 32767, true), 0xcd));
}

MINI_TEST(GamepadMap, PauseMenuFollowsGame) {
    SdlGamepad pad;
    Keys keys;
    pad.button(SDL_CONTROLLER_BUTTON_START, true, true, keys);    // open the pause: Escape
    EXPECT_TRUE(only(keys, 0x01));
    pad.button(SDL_CONTROLLER_BUTTON_START, false, true, keys);
    EXPECT_EQ(keys.count(), 0);
    EXPECT_FALSE(pad.paused());                                   // the game has not reported it yet
    EXPECT_TRUE(pad.setGamePaused(true, keys));                   // the game reports the pause menu open
    EXPECT_TRUE(pad.paused());
    pad.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, true, true, keys); // menu move: Down, not career status
    EXPECT_TRUE(only(keys, 0xd0));
    pad.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false, true, keys);
    pad.button(SDL_CONTROLLER_BUTTON_A, true, true, keys);        // accept: Enter, not handbrake
    EXPECT_TRUE(only(keys, 0x1c));
    pad.button(SDL_CONTROLLER_BUTTON_A, false, true, keys);       // released: still the menu
    EXPECT_EQ(keys.count(), 0);
    EXPECT_TRUE(pad.paused());
    EXPECT_TRUE(pad.setGamePaused(false, keys));                  // the game resumed
    EXPECT_FALSE(pad.paused());
    pad.button(SDL_CONTROLLER_BUTTON_A, true, true, keys);        // driving again: handbrake
    EXPECT_TRUE(only(keys, 0x39));
    pad.button(SDL_CONTROLLER_BUTTON_A, false, true, keys);
    // B in the pause menu: Escape (cancel); the menu stays until the game reports it closed.
    EXPECT_TRUE(pad.setGamePaused(true, keys));
    pad.button(SDL_CONTROLLER_BUTTON_B, true, true, keys);
    EXPECT_TRUE(only(keys, 0x01));
    pad.button(SDL_CONTROLLER_BUTTON_B, false, true, keys);
    EXPECT_TRUE(pad.paused());
    EXPECT_FALSE(pad.setGamePaused(true, keys));                  // no change, nothing to publish
    // Start resumes from the pause menu: Escape, not the menus' Start.
    pad.button(SDL_CONTROLLER_BUTTON_START, true, true, keys);
    EXPECT_TRUE(only(keys, 0x01));
    pad.button(SDL_CONTROLLER_BUTTON_START, false, true, keys);
    // Leaving the race clears the pause state.
    pad.refresh(false, keys);
    EXPECT_FALSE(pad.paused());
}

MINI_TEST(GamepadMap, QuitCombo) {
    EXPECT_TRUE(padQuitCombo(true, true));
    EXPECT_FALSE(padQuitCombo(true, false));
    EXPECT_FALSE(padQuitCombo(false, true));
}

MINI_TEST(GamepadMap, MenuButtons) {
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_A, false), 0x1c));      // accept: Enter
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_B, false), 0x01));      // cancel: Escape
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_START, false), 0x05));  // start ("View Cart"): 4
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_UP, false), 0xc8));
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, false), 0xd0));
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, false), 0xcb));
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false), 0xcd));
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_LEFTX, 32767, false), 0xcd));
    EXPECT_TRUE(only(tilt(SDL_CONTROLLER_AXIS_LEFTY, -32768, false), 0xc8));
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, false), 0x04));  // button 0: 3
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, false), 0x32));   // button 1: M
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_X, false), 0x03));              // button 4: 2
    EXPECT_TRUE(only(press(SDL_CONTROLLER_BUTTON_Y, false), 0x02));              // button 5: 1
}

MINI_TEST(GamepadMap, ModeChangeReleasesKeys) {
    SdlGamepad pad;
    Keys keys;
    pad.button(SDL_CONTROLLER_BUTTON_A, true, true, keys);   // handbrake held
    EXPECT_TRUE(keys.down[0x39]);
    pad.refresh(false, keys);                                // back to a menu: A is accept now
    EXPECT_FALSE(keys.down[0x39]);
    EXPECT_TRUE(keys.down[0x1c]);
}

MINI_TEST(GamepadMap, Rg52PadIsMappedByPosition) {
    const char* m = positionalPadMapping("rk3562-joystick");
    EXPECT_TRUE(m != nullptr);
    if (!m) return;
    const std::string s = m;
    EXPECT_TRUE(s.find("a:b0,") != std::string::npos);   // bottom
    EXPECT_TRUE(s.find("b:b1,") != std::string::npos);   // right
    EXPECT_TRUE(s.find("x:b3,") != std::string::npos);   // left
    EXPECT_TRUE(s.find("y:b2,") != std::string::npos);   // top
    EXPECT_TRUE(s.find("lefttrigger:a2,") != std::string::npos);
    EXPECT_TRUE(s.find("righttrigger:a5,") != std::string::npos);
    EXPECT_TRUE(positionalPadMapping("GO-Super Gamepad") == nullptr);
    EXPECT_TRUE(positionalPadMapping(nullptr) == nullptr);
}

MINI_TEST_MAIN()
