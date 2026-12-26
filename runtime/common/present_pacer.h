#pragma once
// Which screen refresh each frame goes to. With a 30 FPS cap on a 60 Hz panel a frame should stay for exactly two
// refreshes; paced only by a clock, the end of the work drifts around a refresh and frames stay for one or three: the
// average is still 30 and the movement looks uneven. Counters are the panel's refresh numbers (they wrap around).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace present_pacer {

// Refreshes per frame for a cap; 0 = nothing to hold back (no cap, unknown rate, or a rate the cap does not divide).
inline unsigned holdFor(double refreshNs, unsigned cap) {
    if (!cap || !(refreshNs > 0)) return 0;
    const double wanted = 1e9 / cap;
    const double k = std::floor(wanted / refreshNs + 0.5);
    if (k < 2 || std::fabs(k * refreshNs / wanted - 1.0) > 0.05) return 0;
    return static_cast<unsigned>(k);
}

class Pacer {
public:
    void setHold(unsigned refreshes) {
        if (refreshes == hold_) return;
        hold_ = refreshes;
        owed_ = 0;
        restart();
        wait_ = false;
        settle_ = 0;
        patience_ = 1;
        sinceAsked_ = kProof;
    }
    // The frame's work ended at refresh `now`: the refresh to wait for before it goes to the screen (`now` = no wait).
    // waiting: finished frames in line behind it. With one there, a refresh lost by the frame before is made up at once;
    // without, showing this one sooner would only move the gap to the next.
    // early: this frame was finished before the one ahead of it went to the screen.
    uint32_t ready(uint32_t now, unsigned waiting = 0, bool early = false) {
        if (!hold_ || !started_) return now;
        const uint32_t target = shown_ + hold_ - 1;
        const int32_t spare = static_cast<int32_t>(target - now);
        if (sinceAsked_ < kProof && ++sinceAsked_ == kProof && patience_ > 1) patience_ /= 2;
        if (spare <= 0) {
            if (spare < 0 && sinceAsked_ < kProof) { patience_ = std::min(patience_ * 2, kMostPatience); sinceAsked_ = kProof; }
            restart();
            return now;
        }
        if (owed_ && waiting) { --owed_; return target - 1; }
        // Every frame done long before its turn: that is delay left by an old hitch, which the player feels in the controls.
        // The game waits one refresh before its next frame and the line gets shorter; showing a frame sooner instead would
        // be an uneven frame, and often fails: its copy to the screen has to wait for the GPU, busy with the next one.
        if (settle_) { --settle_; return target; }                      // frames begun before the game waited
        early_ = early ? early_ + 1 : 0;
        if (spare < least_) least_ = spare;
        ++seen_;
        if (early_ >= kQuick * patience_ || (seen_ >= kWindow * patience_ && least_ >= 2)) {
            wait_ = true;
            settle_ = kSettle;
            sinceAsked_ = 0;
            restart();
        }
        return target;
    }
    // True once each time the game should begin its next frame a refresh later.
    bool gameShouldWait() { const bool w = wait_; wait_ = false; return w; }
    // Handed to the screen during refresh `now`, so it appears at the next one. Returns how many refreshes the frame
    // before it stayed (0 for the first).
    uint32_t queued(uint32_t now) {
        const uint32_t next = now + 1, stayed = started_ ? next - shown_ : 0;
        if (hold_ && stayed > hold_) owed_ = std::min(owed_ + stayed - hold_, kMostOwed);
        shown_ = next;
        started_ = true;
        return stayed;
    }
private:
    static constexpr unsigned kWindow = 120, kQuick = 15;      // frames: any delay, and frames in line
    static constexpr unsigned kSettle = 6, kProof = 120;       // a refresh missed this soon after the game waited:
    static constexpr unsigned kMostPatience = 8;               // the line was needed, wait longer before the next time
    static constexpr uint32_t kMostOwed = 2;    // a long stop is not followed by a burst
    void restart() { seen_ = early_ = 0; least_ = INT32_MAX; }
    unsigned hold_ = 0, seen_ = 0, early_ = 0, settle_ = 0, patience_ = 1, sinceAsked_ = kProof;
    int32_t least_ = INT32_MAX;
    uint32_t shown_ = 0, owed_ = 0;
    bool started_ = false, wait_ = false;
};

// Some drivers return from the swap once the frame is queued, others once it is on the screen. Taking one for the other
// would hold every frame a refresh too long. Told apart by the frames that were held: their picture was ready, so a
// refresh that passes inside the swap is the swap waiting for it.
class SwapStyle {
public:
    // Refresh during which the frame was queued, from the counter before and after the swap.
    uint32_t queuedAt(bool held, uint32_t before, uint32_t after) {
        if (held) {
            waited_ += after != before;
            if (++seen_ == 60) { blocks_ = waited_ >= 54; seen_ = waited_ = 0; }
        }
        return blocks_ && after != before ? after - 1 : after;
    }
    bool blocks() const { return blocks_; }
private:
    unsigned seen_ = 0, waited_ = 0;
    bool blocks_ = false;
};

// The panel's real refresh period, from the counter and the time of its last refresh.
class RefreshMeter {
public:
    void sample(uint32_t refresh, uint64_t ns) {
        if (!have_) { base_ = refresh; baseNs_ = ns; have_ = true; return; }
        const uint32_t n = refresh - base_;
        if (n < kSpan) return;
        const double p = static_cast<double>(ns - baseNs_) / n;
        if (n < kSpan * 20 && ns > baseNs_ && p > 4e6 && p < 5e7) period_ = p;
        base_ = refresh;
        baseNs_ = ns;
    }
    double periodNs() const { return period_; }   // 0 = not known yet
private:
    static constexpr uint32_t kSpan = 60;
    bool have_ = false;
    uint32_t base_ = 0;
    uint64_t baseNs_ = 0;
    double period_ = 0;
};

}  // namespace present_pacer
