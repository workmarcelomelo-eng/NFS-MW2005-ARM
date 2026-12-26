#pragma once
// Dynamic resolution (NFSMW_DYNAMIC_RES): the city and the cars are drawn into a smaller corner of the back buffer while the
// GPU is close to missing the frame limit. The copy the game itself makes of the finished scene enlarges it, so the last
// pass, the HUD and the menus keep the full size. Nothing is created or freed on a change.
#include <algorithm>
#include <cstdint>

namespace scene_scale {
constexpr int kLevels = 3;                                 // 8/8, 7/8 and 6/8 of each side: 720, 630 and 540 lines
constexpr int kCalm = 45;                                  // frames with room to spare before one step back up
inline int sizeAt(int full, int level) { return full * (8 - level) / 8; }

struct Box { int x, y, w, h; };
// Edges are rounded, not sizes: boxes that touch still touch.
inline Box scaled(const Box& b, int fullW, int fullH, int level) {
    if (!level) return b;
    const int sw = sizeAt(fullW, level), sh = sizeAt(fullH, level);
    const auto at = [](int v, int s, int full) { return static_cast<int>((static_cast<int64_t>(v) * s * 2 + full) / (2 * full)); };
    const int x0 = at(b.x, sw, fullW), x1 = at(b.x + b.w, sw, fullW), y0 = at(b.y, sh, fullH), y1 = at(b.y + b.h, sh, fullH);
    return {x0, y0, x1 - x0, y1 - y0};
}

class Controller {
    int level_ = 0, near_ = 0, calm_ = 0, wait_ = kCalm, sinceUp_ = 1 << 20;
    // What a frame would cost at another size: a quarter of it does not depend on the size.
    static double costAt(double ms, int from, int to) {
        const double f = (8 - from) * (8 - from), t = (8 - to) * (8 - to);
        return ms * (0.25 + 0.75 * t / f);
    }
public:
    int level() const { return level_; }
    // GPU time of a finished frame, the level it was drawn at (frames still in the queue are older than the last change) and
    // the time each frame has (0: no limit, always full size).
    void sample(double gpuMs, int drawnAt, double budgetMs) {
        if (budgetMs <= 0) { level_ = near_ = calm_ = 0; return; }
        if (sinceUp_ < (1 << 20)) ++sinceUp_;
        if (!level_ && sinceUp_ > 1800) wait_ = kCalm;         // a minute at full size: the hard part is over
        if (drawnAt != level_) return;
        const double high = 0.85 * budgetMs;
        if (gpuMs > high) {
            calm_ = 0;
            if (gpuMs <= budgetMs && ++near_ < 2) return;
            near_ = 0;
            int to = level_;
            while (to < kLevels - 1 && (to == level_ || costAt(gpuMs, level_, to) > high)) ++to;
            if (to != level_ && sinceUp_ < 240) wait_ = std::min(wait_ * 2, 720);   // went up too soon: wait longer next time
            level_ = to;
            return;
        }
        near_ = 0;
        if (!level_ || costAt(gpuMs, level_, level_ - 1) > 0.75 * budgetMs) { calm_ = 0; return; }
        if (++calm_ < wait_) return;
        calm_ = 0; sinceUp_ = 0; --level_;
    }
};
}  // namespace scene_scale
