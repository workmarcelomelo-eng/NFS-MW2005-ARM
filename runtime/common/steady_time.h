#pragma once
// The game moves its world in steps of 1/60 s, as many as fit in the time of the last frame, and keeps the rest for the
// next one. The picture shows whole steps only. With every frame on screen for exactly two refreshes of a 60.5 Hz panel, a
// frame lasts 1.98 steps: once every two seconds one of them moved half as much as the others, a small tug at a steady 30 FPS.
// While the presenter holds frames to the panel (present_pacer.h), a frame's time is told to the game in whole refreshes, and
// a refresh as one step. The world then runs at the panel's pace (0.8% faster on a 60.5 Hz one).
#include <algorithm>
#include <cmath>

namespace steady_time {

constexpr double kStepNs = 1e9 / 60.0;

class Clock {
    double rest_ = 0;
    bool on_ = false;
public:
    bool on() const { return on_; }
    // seconds: the frame's time as measured. refreshNs: the panel's period. held: frames are held to the panel now.
    // waitedNs: how much of it the game stood still for the line of finished frames to get shorter (Pacer::gameShouldWait);
    // the screen went on evenly, so the world must too.
    float frame(float seconds, double refreshNs, bool held, double waitedNs = 0) {
        on_ = held && refreshNs > 0 && std::fabs(refreshNs / kStepNs - 1.0) < 0.02 && seconds > 0 && seconds < 0.25f;
        if (!on_) { rest_ = 0; return seconds; }
        const double refreshes = (seconds * 1e9 - waitedNs) / refreshNs + rest_;
        const double whole = std::max(1.0, std::floor(refreshes + 0.5));
        // What was left out goes to the next frame, so no time is lost; it fades, or one late frame would leave every
        // later one near the edge between two numbers.
        rest_ = std::clamp(refreshes - whole, -1.0, 1.0) * 0.98;
        return static_cast<float>(whole / 60.0);
    }
    // The part of a step the game kept. The game counts time in 1/4000 s, so a frame is a hair more or less than its steps:
    // near 0 or 1 that hair would make them 1 and 3 in turns.
    float kept(float part) const { return on_ ? std::clamp(part, 0.3f, 0.7f) : part; }
};

}  // namespace steady_time
