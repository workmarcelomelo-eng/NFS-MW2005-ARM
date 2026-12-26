#pragma once
// The right stick as the mouse in the menus: some screens of the PC game have things only the mouse reaches. The game draws
// its own arrow, small and grey; ours goes over it. It shows up when the stick moves and goes away when left alone; while it is there, R3 is the left button.
#include <algorithm>
#include <atomic>
#include <cmath>

class StickPointer {
public:
    enum What : unsigned { kMove = 1, kDown = 2, kUp = 4, kHide = 8 };   // what the game has to be told
    float x() const { return x_; }                                       // 0..1 of the picture
    float y() const { return y_; }
    bool visible() const { return visible_; }

    // R3. True: the click took it. False: it is free for its other use (the virtual keyboard).
    bool button(bool down, unsigned ms) {
        if (down) {
            if (!visible_) return false;
            taken_ = pressed_ = true;
            release_ = false;
            left_ = ms;
            return true;
        }
        if (!taken_) return false;
        taken_ = false;
        release_ = true;
        return true;
    }
    // rx, ry: the stick, -1..1. menu: false while driving (the stick shifts gears) and under the port's own menus.
    // aspect: width / height of the picture. ms: a clock that may wrap around.
    unsigned tick(float rx, float ry, bool menu, float aspect, unsigned ms) {
        const float seconds = std::min(ms - last_, 100u) / 1000.0f;
        last_ = ms;
        unsigned out = 0;
        if (!menu) {
            if (sent_) out |= kUp;
            if (visible_) out |= kHide;
            visible_ = pressed_ = sent_ = release_ = false;
            return out;
        }
        const float tilt = std::sqrt(rx * rx + ry * ry);
        if (tilt > kRest) {
            const float far = std::min((tilt - kRest) / (1 - kRest), 1.0f), way = kSpeed * far * (0.35f + 0.65f * far) * seconds / tilt;
            x_ = std::clamp(x_ + rx * way / aspect, 0.0f, 1.0f);
            y_ = std::clamp(y_ + ry * way, 0.0f, 1.0f);
            visible_ = true;
            left_ = ms;
            out |= kMove;
        }
        if (pressed_) { pressed_ = false; sent_ = true; downAt_ = ms; out |= kDown; }
        // The game looks once a frame: a quick click has to last for one.
        else if (sent_ && release_ && ms - downAt_ >= kClickMs) { sent_ = release_ = false; left_ = ms; out |= kUp; }
        if (visible_ && !sent_ && !taken_ && ms - left_ > kShownMs) { visible_ = false; out |= kHide; }
        return out;
    }
private:
    static constexpr float kRest = 0.18f, kSpeed = 0.9f;                 // tilt that is still rest; picture heights per second
    static constexpr unsigned kClickMs = 100, kShownMs = 3500;
    float x_ = 0.5f, y_ = 0.5f;
    unsigned last_ = 0, left_ = 0, downAt_ = 0;
    bool visible_ = false, taken_ = false, pressed_ = false, sent_ = false, release_ = false;
};

// Where the arrow is now, for the thread that draws it.
struct PointerPicture { std::atomic<float> x{0}, y{0}; std::atomic<bool> shown{false}, pressed{false}; };
inline PointerPicture& pointerPicture() { static PointerPicture p; return p; }
