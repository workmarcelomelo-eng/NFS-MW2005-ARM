// runtime/common/scene_scale.h: where the reduced scene lands, and when it is reduced and restored.
#include "scene_scale.h"
#include <cstdio>
using namespace scene_scale;
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static int feed(Controller& c, double ms, int frames) { for (int i = 0; i < frames; ++i) c.sample(ms, c.level(), 33.3); return c.level(); }
int main() {
    CHECK(sizeAt(1280, 0) == 1280 && sizeAt(1280, 1) == 1120 && sizeAt(1280, 2) == 960);
    CHECK(sizeAt(720, 1) == 630 && sizeAt(720, 2) == 540 && sizeAt(480, 2) == 360);
    Box full = scaled({0, 0, 1280, 720}, 1280, 720, 2);
    CHECK(full.x == 0 && full.y == 0 && full.w == 960 && full.h == 540);
    // neighbours stay neighbours: no gap and no overlap between two halves of an odd split
    for (int level = 0; level < kLevels; ++level) for (int cut = 1; cut < 1280; ++cut) {
        const Box a = scaled({0, 0, cut, 720}, 1280, 720, level), b = scaled({cut, 0, 1280 - cut, 720}, 1280, 720, level);
        if (a.x + a.w != b.x || b.x + b.w != sizeAt(1280, level)) { CHECK(!"gap"); return 1; }
    }
    { Controller c; CHECK(feed(c, 22, 600) == 0); }                       // light scene: never touched
    { Controller c; feed(c, 30, 1); CHECK(c.level() == 0); CHECK(feed(c, 30, 1) == 1); }  // near the limit: second frame acts
    { Controller c; CHECK(feed(c, 36, 1) >= 1); }                         // over the limit: at once
    { Controller c; CHECK(feed(c, 45, 1) == 2); }                         // far over: straight to the smallest
    { Controller c; feed(c, 45, 1); CHECK(feed(c, 45, 50) == 2); }        // nothing smaller than the smallest
    { Controller c; feed(c, 45, 1); CHECK(feed(c, 14, kCalm - 1) == 2); CHECK(feed(c, 14, 1) == 1); }  // back slowly
    { Controller c; feed(c, 45, 1); CHECK(feed(c, 24, 2000) == 2); }      // would be over again one step up: stays
    { Controller c; c.sample(45, 0, 33.3); const int l = c.level(); for (int i = 0; i < 5; ++i) c.sample(45, 0, 33.3); CHECK(c.level() == l && l == 2); }
    { Controller c; for (int i = 0; i < 9; ++i) c.sample(45, 0, 0); CHECK(c.level() == 0); }  // no frame limit: not used
    {   // a scene that is only heavy at full size must not make the picture swing back and forth
        Controller c; int changes = 0, last = 0;
        for (int i = 0; i < 3000; ++i) { static const double ms[] = {31, 19, 14}; c.sample(ms[c.level()], c.level(), 33.3); if (c.level() != last) { ++changes; last = c.level(); } }
        CHECK(changes <= 16);
    }
    return bad != 0;
}
