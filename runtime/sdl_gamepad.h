#pragma once
// SDL gamepad -> guest input, Xbox 360 layout by position (A = bottom, B = right, X = left, Y = top), the
// defaults of the XtendedInput mod (NFS_XtendedInput.default.ini) that NFS Most Wanted players use on PC.
//
// Buttons always reach the game as its PC keyboard keys, never as joystick buttons: the PC keys are the
// ones the same ini binds to each action ([EventsKB]). The joystick only carries the analog steering (left
// stick X) while driving, so steering stays proportional. Keys are recomputed from the whole pad state on
// every event, so a button and the d-pad that both mean "left" never release each other.
//
// Driving (the game flow is racing, see guestDrivingControls): RT gas, LT brake/reverse, left stick steer
//   (the joystick X axis, and the Left/Right keys near full tilt), A handbrake, B nitrous, X nitrous too, Y speedbreaker,
//   right stick up/down shift up/down, Back reset car, Start pause, RB camera, LB look back.
//   D-pad: Up engage event (Enter), Left world map (M), Down career status (B), Right SMS (Tab).
//   RS click (next song) has no PC key and stays on the virtual keyboard toggle (main.cpp).
//   The speedbreaker is not where the ini says: in the game's key table (speed.exe 0x8F6E84) it is Right Ctrl, or G, and
//   the X key is a second nitrous. A player of the R36S found it.
// Pause menu: the race keeps the racing game flow while paused. Start (Escape) opens it; while the game
//   reports it open (setGamePaused) the menu layout applies: Start or B (Escape) closes it, A is Enter.
// Menus: d-pad / left stick move, A accept, B cancel, Start the front-end Start (key 4); X/Y/RB/LB/LT/RT the
//   front-end buttons 4/5/0/1 and triggers, right stick the front-end right-stick directions, L3 button 2.
//   The right stick also moves the mouse arrow there, and R3 clicks while it shows (common/stick_pointer.h).
#include <SDL.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

// SDL mapping body (after "guid,name,") that puts the RG52 Mini pad ("rk3562-joystick", ROCKNIX) in the
// Xbox 360 positions. Evdev codes, SDL button order: b0 BTN_SOUTH (bottom), b1 BTN_EAST (right),
// b2 BTN_NORTH (top), b3 BTN_WEST (left), b4/b5 L1/R1, b8 select, b9 start, b10 mode, b11/b12 L3/R3,
// b13-b16 d-pad; L2/R2 are analog (a2/a5), right stick a3/a4. ROCKNIX's own gamecontrollerdb maps it by
// label (Nintendo layout: a:b1, b:b0, x:b2, y:b3), so A and B, and X and Y, come out swapped.
static const char* kRk3562PadMapping =
    "a:b0,b:b1,x:b3,y:b2,back:b8,guide:b10,start:b9,leftstick:b11,rightstick:b12,leftshoulder:b4,"
    "rightshoulder:b5,dpup:b13,dpdown:b14,dpleft:b15,dpright:b16,leftx:a0,lefty:a1,rightx:a3,righty:a4,"
    "lefttrigger:a2,righttrigger:a5,platform:Linux,";

// The positional mapping body to install for a pad name, or nullptr to keep SDL's.
inline const char* positionalPadMapping(const char* name) {
    return name && std::strstr(name, "rk3562-joystick") ? kRk3562PadMapping : nullptr;
}

// Select + Start: quit the game (as in the console's other ports). Polled every main-loop pass, so the
// order of the two presses does not matter.
inline bool padQuitCombo(bool back, bool start) { return back && start; }

class SdlGamepad {
public:
    enum Button : unsigned {A,B,X,Y,L1,R1,L2,R2,Start,Select,ThumbL,ThumbR,Up,Down,Left,Right,ButtonCount};

    static int buttonFor(uint8_t b) {
        switch (b) {
        case SDL_CONTROLLER_BUTTON_A: return A;            // south
        case SDL_CONTROLLER_BUTTON_B: return B;            // east
        case SDL_CONTROLLER_BUTTON_X: return X;            // west
        case SDL_CONTROLLER_BUTTON_Y: return Y;            // north
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return L1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return R1;
        case SDL_CONTROLLER_BUTTON_START: return Start;
        case SDL_CONTROLLER_BUTTON_BACK: return Select;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return ThumbL;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return ThumbR;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Right;
        default: return -1;
        }
    }
    template<class SetKey> bool button(uint8_t sdlButton, bool down, bool driving, SetKey&& setKey) {
        const int b = buttonFor(sdlButton);
        if (b < 0) return false;
        buttons_[b] = down;
        apply(driving, setKey);
        return true;
    }
    template<class SetKey> void axis(uint8_t sdlAxis, int16_t raw, bool driving, SetKey&& setKey) {
        const float v = raw < 0 ? raw / 32768.0f : raw / 32767.0f;
        switch (sdlAxis) {
        case SDL_CONTROLLER_AXIS_LEFTX: stickX_ = dead(v); break;
        case SDL_CONTROLLER_AXIS_LEFTY: stickY_ = dead(v); break;
        case SDL_CONTROLLER_AXIS_RIGHTX: rightX_ = dead(v); break;
        case SDL_CONTROLLER_AXIS_RIGHTY: rightY_ = dead(v); break;
        // Analog on the RG52 Mini; digital pads (R36S L2/R2) report 0 or 32767.
        case SDL_CONTROLLER_AXIS_TRIGGERLEFT: leftTrigger_ = v > 0.05f ? v : 0.0f; break;
        case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: rightTrigger_ = v > 0.05f ? v : 0.0f; break;
        default: return;
        }
        apply(driving, setKey);
    }
    // The game's pause menu, from the game (guestPauseOpen): the menu layout while it is open. Buttons never
    // change it, so A or B in the menu keeps the menu layout until the game closes it.
    template<class SetKey> bool setGamePaused(bool open, SetKey&& setKey) {
        if (open == paused_) return false;
        paused_ = open;
        apply(driving_, setKey);
        return true;
    }
    // Returns true when the driving/menu mode changed (the joystick state must be republished).
    template<class SetKey> bool refresh(bool driving, SetKey&& setKey) {
        if (driving == driving_) return false;
        paused_ = false;
        apply(driving, setKey);
        return true;
    }
    template<class SetKey> void releaseAll(SetKey&& setKey) {
        buttons_.fill(false);
        stickX_ = stickY_ = rightX_ = rightY_ = leftTrigger_ = rightTrigger_ = 0;
        apply(driving_, setKey);
    }
    bool held(Button b) const { return buttons_[b]; }
    bool paused() const { return paused_; }
    bool inMenus() const { return !driving_ || paused_; }
    float rightX() const { return rightX_; }
    float rightY() const { return rightY_; }

    // The guest joystick: left stick X while driving (proportional steering), nothing else.
    void padState(float axes[6], uint32_t& buttons, int& hatX, int& hatY) const {
        for (int i = 0; i < 6; ++i) axes[i] = 0;
        axes[0] = driving_ && !paused_ ? stickX_ : 0.0f;
        buttons = 0;
        hatX = hatY = 0;
    }

private:
    std::array<bool, ButtonCount> buttons_{};
    float stickX_ = 0, stickY_ = 0, rightX_ = 0, rightY_ = 0, leftTrigger_ = 0, rightTrigger_ = 0;
    std::array<bool, 256> sent_{};
    bool driving_ = false;
    bool paused_ = false;   // racing game flow, pause menu open

    static float dead(float v) { return std::fabs(v) < 0.10f ? 0.0f : v; }

    template<class SetKey> void apply(bool driving, SetKey& setKey) {
        std::array<bool, 256> want{};
        // Hysteresis keeps a stick resting near the threshold from chattering.
        auto past = [&](float value, unsigned scan) { return value > (sent_[scan] ? .25f : .4f); };
        const bool menu = !driving || paused_;
        if (!menu) {
            // [EventsKB] keys: Up gas, Down brake, Space handbrake, Left Alt or X nitrous, Right Ctrl or G speedbreaker,
            // Left Shift / Left Ctrl shift up/down, R reset, Escape pause, C camera, L look back,
            // Enter engage event, M map, B career status, Tab SMS. The stick steers through the joystick.
            want[0xc8] = buttons_[R2] || past(rightTrigger_, 0xc8);
            want[0xd0] = buttons_[L2] || past(leftTrigger_, 0xd0);
            want[0x39] = buttons_[A];
            want[0x38] = buttons_[B];
            want[0x2d] = buttons_[X];
            want[0x9d] = want[0x22] = buttons_[Y];   // both: a profile may have changed one of them
            want[0x2a] = past(-rightY_, 0x2a);
            want[0x1d] = past(rightY_, 0x1d);
            want[0x13] = buttons_[Select];
            want[0x01] = buttons_[Start];
            want[0x2e] = buttons_[R1];
            want[0x26] = buttons_[L1];
            want[0x1c] = buttons_[Up];
            want[0x32] = buttons_[Left];
            want[0x30] = buttons_[Down];
            want[0x0f] = buttons_[Right];
            // Near full tilt the stick also presses the steering keys (Left/Right), in case the profile does
            // not steer with the joystick axis.
            auto far = [&](float value, unsigned scan) { return value > (sent_[scan] ? .6f : .75f); };
            want[0xcb] = far(-stickX_, 0xcb);
            want[0xcd] = far(stickX_, 0xcd);
        } else {
            want[0xcb] = buttons_[Left] || past(-stickX_, 0xcb); want[0xcd] = buttons_[Right] || past(stickX_, 0xcd);
            want[0xc8] = buttons_[Up] || past(-stickY_, 0xc8); want[0xd0] = buttons_[Down] || past(stickY_, 0xd0);
            // Start is a button of its own in the menus: "View Cart" in every shop screen, and the title screen. Its
            // key is the 4 the game draws (tried on the title screen: Space, the FE_ACTION_START of the key table in
            // speed.exe, does nothing). In the pause menu Start resumes (Escape).
            want[0x1c] = buttons_[A];
            want[0x05] = buttons_[Start] && !driving;
            want[0x01] = buttons_[B] || (buttons_[Start] && driving);
            // Front-end buttons (the game's key table, speed.exe 0x8F6E84): RB 3, LB M, L3 T, X 2, Y 1, LT 9, RT 0,
            // right stick W/S/A/D.
            want[0x04] = buttons_[R1];
            want[0x32] = buttons_[L1];
            want[0x14] = buttons_[ThumbL];
            want[0x03] = buttons_[X];
            want[0x02] = buttons_[Y];
            want[0x0a] = buttons_[L2] || past(leftTrigger_, 0x0a);
            want[0x0b] = buttons_[R2] || past(rightTrigger_, 0x0b);
            want[0x11] = past(-rightY_, 0x11); want[0x1f] = past(rightY_, 0x1f);
            want[0x1e] = past(-rightX_, 0x1e); want[0x20] = past(rightX_, 0x20);
        }
        driving_ = driving;
        for (unsigned scan = 0; scan < 256; ++scan)
            if (want[scan] != sent_[scan]) { sent_[scan] = want[scan]; setKey(scan, want[scan]); }
    }
};
