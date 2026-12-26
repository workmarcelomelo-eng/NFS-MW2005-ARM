#pragma once
// Dynamic resolution (NFSMW_DYNAMIC_RES): the city and the cars are drawn into a smaller corner of the back buffer while the
// GPU is close to missing the frame limit. The copy the game itself makes of the finished scene enlarges it, so the last
// pass, the HUD and the menus keep the full size. Nothing is created or freed on a change.
#include <algorithm>
#include <cstdint>

namespace scene_scale {
// `cut`: how much smaller each side is, in percent: 0 is the full size, 25 is 960x540 of 1280x720, or 480x360 of 640x480.
constexpr int kStep = 5;
constexpr int kCalm = 45;                                  // frames with room to spare before a step back up
inline int sizeAt(int full, int cut) { return full * (100 - cut) / 100; }
// What a frame would take at another size: a quarter of it does not depend on the size.
inline double costAt(double ms, int from, int to) {
    const double f = (100 - from) * (100 - from), t = (100 - to) * (100 - to);
    return ms * (0.25 + 0.75 * t / f);
}

struct Box { int x, y, w, h; };
// Edges are rounded, not sizes: boxes that touch still touch.
inline Box scaled(const Box& b, int fullW, int fullH, int cut) {
    if (!cut) return b;
    const int sw = sizeAt(fullW, cut), sh = sizeAt(fullH, cut);
    const auto at = [](int v, int s, int full) { return static_cast<int>((static_cast<int64_t>(v) * s * 2 + full) / (2 * full)); };
    const int x0 = at(b.x, sw, fullW), x1 = at(b.x + b.w, sw, fullW), y0 = at(b.y, sh, fullH), y1 = at(b.y + b.h, sh, fullH);
    return {x0, y0, x1 - x0, y1 - y0};
}

class Controller {
    int cut_ = 0, near_ = 0, calm_ = 0, wait_ = kCalm, sinceUp_ = 1 << 20;
    bool climbing_ = false;                                    // the last change was a step up
public:
    int cut() const { return cut_; }
    // GPU time of a finished frame, the cut it was drawn with (frames still in the queue are older than the last change), the
    // time each frame has (0: no limit, always full size) and the largest cut the player allows.
    void sample(double gpuMs, int drawnWith, double budgetMs, int most) {
        if (budgetMs <= 0) { cut_ = near_ = calm_ = 0; return; }
        cut_ = std::min(cut_, most);
        if (sinceUp_ < (1 << 20)) ++sinceUp_;
        if (sinceUp_ > 900) wait_ = kCalm;                     // half a minute since the last step up: whatever undid it is over
        if (drawnWith != cut_) return;
        const double high = 0.85 * budgetMs, room = 0.8 * budgetMs;
        if (gpuMs > high) {
            calm_ = std::max(0, calm_ - 6);                    // a lone slow frame sets the way back up a little, no more
            if (++near_ < 2) return;
            near_ = 0;
            if (cut_ == most) return;
            do cut_ = std::min(cut_ + kStep, most); while (cut_ < most && costAt(gpuMs, drawnWith, cut_) > room);
            if (sinceUp_ < 240) wait_ = std::min(wait_ * 2, 480);   // went up too soon: wait longer next time
            calm_ = 0; climbing_ = false;
            return;
        }
        near_ = 0;
        int up = cut_;                                         // as far as there is room for, ten at most
        while (up > 0 && up > cut_ - 2 * kStep && costAt(gpuMs, cut_, std::max(up - kStep, 0)) <= room) up = std::max(up - kStep, 0);
        if (up == cut_) { calm_ = std::max(0, calm_ - 2); return; }
        if (++calm_ < wait_) return;
        if (climbing_) wait_ = std::max(wait_ / 2, kCalm);     // the step before held: the way up is getting clear
        calm_ = 0; sinceUp_ = 0; cut_ = up; climbing_ = true;
    }
};
}  // namespace scene_scale
