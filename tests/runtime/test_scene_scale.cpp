// runtime/common/scene_scale.h: where the reduced scene lands, and when it is reduced and restored.
#include "scene_scale.h"
#include <cstdio>
using namespace scene_scale;
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static const double B = 33.3;
static int feed(Controller& c, double ms, int frames, int most = 50) { for (int i = 0; i < frames; ++i) c.sample(ms, c.cut(), B, most); return c.cut(); }
// A scene that takes `ms` at full size: what it takes with the picture reduced.
static int play(Controller& c, double ms, int frames, int most = 50) { for (int i = 0; i < frames; ++i) c.sample(costAt(ms, 0, c.cut()), c.cut(), B, most); return c.cut(); }
int main() {
    CHECK(sizeAt(1280, 0) == 1280 && sizeAt(1280, 25) == 960 && sizeAt(720, 25) == 540 && sizeAt(1280, 50) == 640);
    CHECK(sizeAt(640, 50) == 320 && sizeAt(480, 50) == 240 && sizeAt(480, 10) == 432);     // the R36S's screen
    Box full = scaled({0, 0, 1280, 720}, 1280, 720, 25);
    CHECK(full.x == 0 && full.y == 0 && full.w == 960 && full.h == 540);
    // neighbours stay neighbours: no gap and no overlap between two halves of an odd split
    for (int size : {1280, 640, 854}) for (int cut = 0; cut <= 50; cut += kStep) for (int at = 1; at < size; ++at) {
        const Box a = scaled({0, 0, at, 480}, size, 480, cut), b = scaled({at, 0, size - at, 480}, size, 480, cut);
        if (a.x + a.w != b.x || b.x + b.w != sizeAt(size, cut)) { CHECK(!"gap"); return 1; }
    }
    { Controller c; CHECK(play(c, 22, 600) == 0); }                       // light scene: never touched
    { Controller c; CHECK(feed(c, 30, 1) == 0); CHECK(feed(c, 30, 1) > 0); }        // near the limit: a lone frame is a load, two are the scene
    { Controller c; feed(c, 30, 2); CHECK(c.cut() <= 10); }               // a little over: a little smaller
    { Controller c; CHECK(feed(c, 90, 2) == 50); CHECK(feed(c, 90, 50) == 50); }    // far over: straight to the smallest, never below
    for (int most = 5; most <= 50; most += 5) { Controller c; CHECK(feed(c, 90, 200, most) == most); }  // the player's limit, reached and kept
    { Controller c; feed(c, 90, 2, 50); c.sample(20, 50, B, 25); CHECK(c.cut() == 25); }                // raised in the menu: at once
    { Controller c; feed(c, 90, 2); CHECK(feed(c, 9, kCalm - 1) == 50); CHECK(feed(c, 9, 1) == 40); }   // back slowly, ten at most
    { Controller c; feed(c, 90, 2, 25); feed(c, 9, 3 * kCalm, 25); CHECK(c.cut() == 0); }               // also from a limit off the grid of ten
    { Controller c; play(c, 40, 10); const int l = c.cut(); CHECK(l > 0 && l < 50); play(c, 40, 2000); CHECK(c.cut() >= l - 5 && c.cut() <= l + 5); }
    { Controller c; c.sample(90, 0, B, 50); c.sample(90, 0, B, 50); const int l = c.cut(); for (int i = 0; i < 5; ++i) c.sample(90, 0, B, 50); CHECK(c.cut() == l); }
    { Controller c; for (int i = 0; i < 9; ++i) c.sample(90, 0, 0, 50); CHECK(c.cut() == 0); }          // no frame limit: not used
    {   // a scene heavier at full size than its reduced frames suggest must not make the picture swing back and forth
        Controller c; int changes = 0, last = 0;
        for (int i = 0; i < 3000; ++i) { c.sample(c.cut() < 10 ? 31 : 16, c.cut(), B, 50); if (c.cut() != last) { ++changes; last = c.cut(); } }
        CHECK(changes <= 24);   // in 100 s
    }
    {   // a real race: heavy stretches made it wait longer, then a light one with a lone slow frame every second or so.
        // Those must not keep the picture small (player's session of 26/12/2026: 82% of the frames stayed at the smallest).
        Controller c;
        for (int k = 0; k < 6; ++k) { feed(c, 90, 2); play(c, 20, 100); }
        feed(c, 90, 2);
        for (int i = 0; i < 1800; ++i) c.sample(i % 40 == 39 ? 32 : costAt(20, 0, c.cut()), c.cut(), B, 50);
        CHECK(c.cut() == 0);
    }
    return bad != 0;
}
