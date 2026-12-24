// The car's shadow over a kerb (runtime/common/car_shadow.h): a mesh of 4x4 points laid on the ground must not pass under it.
#include "mini_test.h"
#include "car_shadow.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kOff = 0.02f, kWide = 2.1f, kLong = 4.9f;   // the game's own gap and a car's size, metres
struct World {
    float gx, gy;               // the road's slope along the car's width and length
    float kerb, at, angle;      // height, distance from the car's middle, direction
    float ground(float x, float y) const {
        const float side = x * std::cos(angle) + y * std::sin(angle);
        return 100 + gx * x + gy * y + (side > at ? kerb : 0.0f);
    }
};
float px(float i) { return (i / 3 - 0.5f) * kWide; }
float py(float j) { return (j / 3 - 0.5f) * kLong; }
void sample(const World& w, float* h) { for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) h[4 * j + i] = w.ground(px(i), py(j)) + kOff; }
// Part of the shadow that the ground hides, and its largest height above the ground. The strips are triangles.
void look(const World& w, const float* h, float& hidden, float& highest) {
    int under = 0, all = 0; highest = 0;
    for (int b = 0; b < 60; ++b) for (int a = 0; a < 60; ++a) {
        const float u = (a + 0.5f) / 20, v = (b + 0.5f) / 20;
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const float s = u - i, t = v - j, p = h[4 * j + i], q = h[4 * j + i + 1], r = h[4 * j + 4 + i], o = h[4 * j + 5 + i];
        const float z = s + t < 1 ? p + (q - p) * s + (r - p) * t : o + (r - o) * (1 - s) + (q - o) * (1 - t);
        const float above = z - w.ground(px(u), py(v));
        ++all; under += above < 0; highest = std::max(highest, above);
    }
    hidden = float(under) / all;
}
template <class F> void everyKerb(F f) {
    for (float gx : {0.0f, 0.06f, -0.1f}) for (float gy : {0.0f, 0.12f, -0.2f}) for (float kerb : {0.08f, 0.15f, 0.25f})
        for (float at = -1.2f; at <= 1.2f; at += 0.1f) for (float angle = 0; angle < 6.2f; angle += 0.3f) f(World{gx, gy, kerb, at, angle});
}
}  // namespace

MINI_TEST(CarShadow, TheGamesOwnMeshIsCutByAKerb) {   // what the player saw: a third of the shadow gone
    const World w{0, 0, 0.15f, -0.3f, 0};
    float h[16], hidden, highest;
    sample(w, h); look(w, h, hidden, highest);
    EXPECT_TRUE(hidden > 0.15f);
}
MINI_TEST(CarShadow, NoPartIsUnderTheGround) {
    float worst = 0, top = 0;
    everyKerb([&](const World& w) {
        float h[16], hidden, highest;
        sample(w, h); car_shadow_over_steps(h, 1); look(w, h, hidden, highest);
        worst = std::max(worst, hidden); top = std::max(top, highest - w.kerb);
    });
    EXPECT_TRUE(worst < 0.001f);
    EXPECT_TRUE(top < 0.06f);       // it floats no higher than the kerb itself
}
MINI_TEST(CarShadow, AFlatOrSlopingRoadKeepsTheGamesShadow) {
    for (float gx : {0.0f, 0.1f, -0.3f}) for (float gy : {0.0f, 0.2f, -0.4f}) {
        float h[16], was[16];
        sample(World{gx, gy, 0, 9, 0}, h); std::copy(h, h + 16, was);
        car_shadow_over_steps(h, 1);
        for (int i = 0; i < 16; ++i) EXPECT_TRUE(std::fabs(h[i] - was[i]) < 0.001f);
    }
}
MINI_TEST(CarShadow, HeightsThatAreNotGroundAreLeftAlone) {
    float h[16]; sample(World{0, 0, 0.15f, -0.3f, 0}, h);
    h[3] = -431602080.0f; h[7] = -100.0f; h[12] = NAN;
    car_shadow_over_steps(h, 1);
    EXPECT_TRUE(h[3] == -431602080.0f); EXPECT_TRUE(h[7] == -100.0f); EXPECT_TRUE(std::isnan(h[12]));
    for (int i : {0, 1, 2, 4, 5, 6, 8, 9, 10}) EXPECT_TRUE(h[i] > 99.9f && h[i] < 100.4f);
    float none[16]; std::fill(none, none + 16, -431602080.0f);
    car_shadow_over_steps(none, 1);
    for (float v : none) EXPECT_TRUE(v == -431602080.0f);
}
MINI_TEST(CarShadow, AWallIsNotClimbed) {
    float h[16]; const World w{0, 0, 1.5f, 0.5f, 0};
    sample(w, h); car_shadow_over_steps(h, 1);
    for (int j = 0; j < 4; ++j) EXPECT_TRUE(h[4 * j] < 100.05f && h[4 * j + 1] < 100.05f);
}
MINI_TEST(CarShadow, PointsMayLieApartInMemory) {     // the game keeps x, y, z, w per point
    float h[16], xyzw[64];
    const World w{0.05f, 0, 0.15f, 0.2f, 0.4f};
    sample(w, h);
    for (int i = 0; i < 16; ++i) { xyzw[4 * i] = 7; xyzw[4 * i + 1] = h[i]; xyzw[4 * i + 2] = 8; xyzw[4 * i + 3] = 9; }
    car_shadow_over_steps(h, 1); car_shadow_over_steps(xyzw + 1, 4);
    for (int i = 0; i < 16; ++i) { EXPECT_TRUE(xyzw[4 * i + 1] == h[i]); EXPECT_TRUE(xyzw[4 * i] == 7 && xyzw[4 * i + 2] == 8 && xyzw[4 * i + 3] == 9); }
}
// A point where the game finds no ground gets the height of the car's middle: right on the flat, wrong on every slope.
namespace {
struct Laid { float h[16], body[16]; bool found[16]; };
Laid laid(const World& w, float tilt, bool (*lost)(int i, int j)) {
    Laid l;
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
        const int k = 4 * j + i;
        l.body[k] = 100.5f + (w.gx + tilt) * px(i) + (w.gy - tilt) * py(j);     // the car rides over the road, not quite level with it
        l.found[k] = !lost(i, j);
        l.h[k] = l.found[k] ? w.ground(px(i), py(j)) + kOff : w.ground(0, 0);
    }
    return l;
}
}
MINI_TEST(CarShadow, PointsWithoutGroundFollowTheSlope) {
    bool (*lost[])(int, int) = {[](int i, int j) { return i == 3 && j == 3; }, [](int i, int) { return i == 3; }, [](int, int j) { return j == 0; },
                                [](int, int j) { return j > 1; }, [](int i, int j) { return i == 0 || j == 3; }};
    for (float gx : {0.0f, 0.15f, -0.25f}) for (float gy : {0.0f, 0.2f, -0.35f}) for (float tilt : {0.0f, 0.04f}) for (auto which : lost) {
        const World w{gx, gy, 0, 9, 0};
        Laid l = laid(w, tilt, which);
        CarShadowLast last;
        float hidden, highest;
        car_shadow_fill(l.h, 1, l.found, l.body, last, 0, 0);
        look(w, l.h, hidden, highest);
        EXPECT_TRUE(hidden < 0.001f); EXPECT_TRUE(highest < 0.03f);
    }
}
MINI_TEST(CarShadow, PointsWithGroundAreNotTouched) {
    const World w{0.1f, -0.2f, 0.15f, -0.3f, 0.4f};
    Laid l = laid(w, 0.03f, [](int i, int j) { return i == 2 && j == 1; });
    const Laid was = l;
    CarShadowLast last;
    car_shadow_fill(l.h, 1, l.found, l.body, last, 0, 0);
    for (int k = 0; k < 16; ++k) if (l.found[k]) EXPECT_TRUE(l.h[k] == was.h[k]);
}
MINI_TEST(CarShadow, NoGroundAtAllFollowsTheCarForAMoment) {
    const World w{0.1f, 0.3f, 0, 9, 0};
    CarShadowLast last;
    Laid good = laid(w, 0, [](int, int) { return false; });
    car_shadow_fill(good.h, 1, good.found, good.body, last, 10, 20);
    Laid none = laid(w, 0, [](int, int) { return true; });
    float hidden, highest;
    car_shadow_fill(none.h, 1, none.found, none.body, last, 11.5f, 20);
    look(w, none.h, hidden, highest);
    EXPECT_TRUE(hidden < 0.001f); EXPECT_TRUE(highest < 0.03f);
    // carried elsewhere, or a car that never had ground: the game's own
    Laid far = laid(w, 0, [](int, int) { return true; }); const Laid was = far;
    car_shadow_fill(far.h, 1, far.found, far.body, last, 400, 20);
    for (int k = 0; k < 16; ++k) EXPECT_TRUE(far.h[k] == was.h[k]);
    CarShadowLast never;
    car_shadow_fill(far.h, 1, far.found, far.body, never, 0, 0);
    for (int k = 0; k < 16; ++k) EXPECT_TRUE(far.h[k] == was.h[k]);
    // and not for ever
    for (int n = 0; n < 60; ++n) { far = laid(w, 0, [](int, int) { return true; }); car_shadow_fill(far.h, 1, far.found, far.body, last, 11.5f, 20); }
    for (int k = 0; k < 16; ++k) EXPECT_TRUE(far.h[k] == was.h[k]);
}
// Ground found, but of something under the road: that part of the shadow was buried, with straight edges (photo of 24/12).
MINI_TEST(CarShadow, PointsFarUnderTheOthersComeBackToTheRoad) {
    bool (*lost[])(int, int) = {[](int i, int j) { return i == 3 && j == 3; }, [](int i, int) { return i == 3; }, [](int i, int j) { return i == 3 && j != 1; },
                                [](int, int j) { return j == 0; }};
    for (float gx : {0.0f, 0.15f, -0.25f}) for (float gy : {0.0f, 0.2f, -0.35f}) for (float down : {0.25f, 0.45f, 1.0f, 2.0f, 12.0f}) for (auto which : lost) {
        const World w{gx, gy, 0, 9, 0};
        Laid l = laid(w, 0.03f, which);
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) if (which(i, j)) { l.found[4 * j + i] = true; l.h[4 * j + i] = w.ground(px(i), py(j)) - down; }
        CarShadowLast last;
        float hidden, highest;
        car_shadow_fill(l.h, 1, l.found, l.body, last, 0, 0);
        look(w, l.h, hidden, highest);
        EXPECT_TRUE(hidden < 0.001f); EXPECT_TRUE(highest < 0.03f);
    }
}
// Nearer to the camera and at the same place of the picture: the road drawn a little above the one searched does not cover it.
MINI_TEST(CarShadow, PullingMovesTowardsTheCameraOnly) {
    // a camera at (10, -6, 3) looking along y and down: right, up, forward; projection with near 0.5, far 5000
    const float eye[3] = {10, -6, 3}, f[3] = {0, 0.9539f, -0.3f}, u[3] = {0, 0.3f, 0.9539f}, r[3] = {1, 0, 0};
    const float a = 5000 / (5000 - 0.5f), b = -0.5f * a;
    float c[16];
    const auto row = [&](int k, const float* v, float scale, float add) { for (int i = 0; i < 3; ++i) c[4 * k + i] = v[i] * scale; c[4 * k + 3] = -(v[0] * eye[0] + v[1] * eye[1] + v[2] * eye[2]) * scale + add; };
    row(0, r, 1.3f, 0); row(1, u, 1.8f, 0); row(2, f, a, b); row(3, f, 1, 0);
    const auto clip = [&](const float* p, int k) { return c[4 * k] * p[0] + c[4 * k + 1] * p[1] + c[4 * k + 2] * p[2] + c[4 * k + 3]; };
    // Strips as the game draws them, 8 points of 6 numbers, on a flat road, on one that rises away from the camera until it is as
    // high as the camera, and on one that leans.
    for (float gx : {0.0f, 0.3f}) for (float gy : {0.0f, 0.12f, 0.3f}) for (float y : {0.0f, 8.0f, 30.0f}) for (bool turned : {false, true}) {
        float v[48], was[48];
        for (int k = 0; k < 8; ++k) {
            const float x = 9 + (k & 1) * 0.6f, z = y + (k / 2) * 1.6f;
            float* q = v + 6 * k;
            q[0] = turned ? 18.6f - x : x; q[1] = z; q[2] = gx * (q[0] - 10) + gy * (z + 6); q[3] = 7; q[4] = 8; q[5] = 9;
        }
        std::copy(v, v + 48, was);
        car_shadow_pull(v, c, 0.15f);
        const float up = 1 / std::sqrt(1 + gx * gx + gy * gy);
        for (int k = 0; k < 8; ++k) {
            const float *q = v + 6 * k, *o = was + 6 * k;
            const float over = (q[2] - gx * (q[0] - 10) - gy * (q[1] + 6)) * up;     // from the road, not in height
            EXPECT_TRUE(std::fabs(over - 0.15f) < 0.005f);
            for (int e : {0, 1}) EXPECT_TRUE(std::fabs(clip(q, e) / clip(q, 3) - clip(o, e) / clip(o, 3)) < 0.002f);
            EXPECT_TRUE(clip(q, 2) / clip(q, 3) < clip(o, 2) / clip(o, 3));
            EXPECT_TRUE(q[3] == 7 && q[4] == 8 && q[5] == 9);
        }
    }
    float close[48], same[48];
    for (int k = 0; k < 8; ++k) { close[6 * k] = 9.7f + (k & 1) * 0.6f; close[6 * k + 1] = -5.8f + (k / 2) * 0.1f; close[6 * k + 2] = 2.9f; }
    std::copy(close, close + 48, same);
    car_shadow_pull(close, c, 0.15f);                                  // never up to or past the camera
    for (int k = 0; k < 8; ++k) EXPECT_TRUE(close[6 * k + 2] < 2.96f);
    const float zero[16] = {}; car_shadow_pull(same, zero, 0.15f);     // no camera: left alone
    for (int k = 0; k < 8; ++k) EXPECT_TRUE(same[6 * k + 2] == 2.9f);
}
MINI_TEST(CarShadow, OnlyTheMarkedColourIsTheShadow) {
    const uint32_t c = car_shadow_mark(0xDC808080u);
    EXPECT_EQ(c >> 24, 0xDCu);
    EXPECT_TRUE(car_shadow_marked(c)); EXPECT_FALSE(car_shadow_marked(0xDC808080u)); EXPECT_FALSE(car_shadow_marked(0xFFFFFFFFu));
    EXPECT_TRUE(car_shadow_marked((c & 0xFF00FF00u) | (c & 0xFFu) << 16 | (c >> 16 & 0xFFu)));     // the game swaps red and blue on the way
}
MINI_TEST(CarShadow, TheToneOnlyChangesTheDarkness) {
    const uint32_t game = 0xDC808080u;
    EXPECT_EQ(car_shadow_tone(game, 0), game);
    EXPECT_EQ(car_shadow_tone(game, -1), game);        // a value the menu does not offer
    uint32_t before = game >> 24;
    for (int tone = 1; tone < 4; ++tone) {
        const uint32_t c = car_shadow_tone(game, tone);
        EXPECT_EQ(c & 0xFFFFFFu, 0x808080u);
        EXPECT_TRUE((c >> 24) < before && (c >> 24) > 0);
        before = c >> 24;
    }
    EXPECT_EQ(car_shadow_tone(0x00808080u, 2), 0x00808080u);   // none stays none
}

MINI_TEST(CarShadow, TheCarKeepsTheShadowOff) {   // in the garage it lay over the lower 15 cm of the wheels and the sills
    // what the car paints with depth is marked, and the shadow stays out of the mark
    EXPECT_TRUE(car_stencil(true, false, true, true, false) == CarStencil::kMark);
    EXPECT_TRUE(car_stencil(true, false, false, false, true) == CarStencil::kAvoid);
    EXPECT_TRUE(car_stencil(true, false, true, false, false) == CarStencil::kNone);    // glass over the car
    EXPECT_TRUE(car_stencil(true, false, false, true, false) == CarStencil::kNone);    // the road
    // a draw where the game itself uses the stencil, or a screen without one, is left as it was
    EXPECT_TRUE(car_stencil(true, true, true, true, false) == CarStencil::kNone);
    EXPECT_TRUE(car_stencil(false, false, true, true, false) == CarStencil::kNone);
    EXPECT_TRUE(car_stencil(false, false, false, false, true) == CarStencil::kNone);
}
MINI_TEST(CarShadow, TheMirroredCarUnderAFloorKeepsNothingOff) {
    // The safe house paints the car upside down under its shiny floor, then the room, then the car itself. The marks of
    // the first cut the shadow on the floor off: they go before the car itself is marked.
    CarMarks marks;
    EXPECT_FALSE(marks.stale(CarStencil::kMark, true));    // the mirrored car
    EXPECT_FALSE(marks.stale(CarStencil::kMark, true));
    EXPECT_FALSE(marks.stale(CarStencil::kNone, true));    // the room
    EXPECT_FALSE(marks.stale(CarStencil::kNone, false));   // its floor, see-through
    EXPECT_TRUE(marks.stale(CarStencil::kMark, true));     // the car: once
    EXPECT_FALSE(marks.stale(CarStencil::kMark, true));
    EXPECT_FALSE(marks.stale(CarStencil::kAvoid, false));
    // The street: the world, then all cars, their shadows and glass in between. Nothing is cleared.
    marks = {};
    EXPECT_FALSE(marks.stale(CarStencil::kNone, true));
    for (int car = 0; car < 3; ++car) {
        EXPECT_FALSE(marks.stale(CarStencil::kMark, true));
        EXPECT_FALSE(marks.stale(CarStencil::kAvoid, false));
        EXPECT_FALSE(marks.stale(CarStencil::kNone, false));
    }
}
MINI_TEST_MAIN()
