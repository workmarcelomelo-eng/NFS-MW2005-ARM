// runtime/common/stick_pointer.h: the game's mouse arrow, moved by the right stick in the menus.
#include "mini_test.h"
#include "stick_pointer.h"
#include <cmath>

namespace {
constexpr float kWide = 16.0f / 9;
struct Hand {
    StickPointer p;
    unsigned ms = 1000, seen = 0;
    Hand() { p.tick(0, 0, true, kWide, ms); }
    void hold(float x, float y, unsigned forMs, bool menu = true) {
        for (unsigned i = 0; i < forMs; i += 5) { ms += 5; seen |= p.tick(x, y, menu, kWide, ms); }
    }
};
}

MINI_TEST(StickPointer, StaysAwayUntilTheStickMoves) {
    Hand h;
    h.hold(0, 0, 1000);
    h.hold(0.12f, -0.10f, 1000);                    // a stick that does not rest at zero
    EXPECT_FALSE(h.p.visible());
    EXPECT_EQ(h.seen, 0u);
    EXPECT_FALSE(h.p.button(true, h.ms));           // R3 is still the keyboard's
    EXPECT_FALSE(h.p.button(false, h.ms));
}
MINI_TEST(StickPointer, MovesTheSameInBothDirectionsAndStopsAtTheEdges) {
    Hand h;
    h.hold(1, 0, 300);
    const float right = (h.p.x() - 0.5f) * kWide;
    h.hold(0, 1, 300);
    EXPECT_TRUE(h.p.visible() && right > 0.1f && std::fabs((h.p.y() - 0.5f) - right) < 0.02f);
    h.hold(1, 1, 5000);
    EXPECT_TRUE(h.p.x() == 1.0f && h.p.y() == 1.0f);
    h.hold(-1, -1, 9000);
    EXPECT_TRUE(h.p.x() == 0.0f && h.p.y() == 0.0f);
}
MINI_TEST(StickPointer, ALightTiltIsForAiming) {
    Hand slow, fast;
    slow.hold(0.4f, 0, 300); fast.hold(1, 0, 300);
    EXPECT_TRUE(slow.p.x() > 0.5f && (fast.p.x() - 0.5f) > 4 * (slow.p.x() - 0.5f));
}
MINI_TEST(StickPointer, GoesAwayWhenLeftAlone) {
    Hand h;
    h.hold(1, 0, 100);
    h.seen = 0; h.hold(0, 0, 3000);
    EXPECT_TRUE(h.p.visible() && !(h.seen & StickPointer::kHide));
    h.hold(0, 0, 1000);
    EXPECT_TRUE(!h.p.visible() && (h.seen & StickPointer::kHide));
}
MINI_TEST(StickPointer, AQuickClickLastsLongEnoughForTheGameToSee) {
    Hand h;
    h.hold(1, 0, 100);
    h.seen = 0;
    EXPECT_TRUE(h.p.button(true, h.ms));
    h.hold(0, 0, 10);
    EXPECT_TRUE(h.p.button(false, h.ms) && (h.seen & StickPointer::kDown));
    h.hold(0, 0, 50);
    EXPECT_FALSE(h.seen & StickPointer::kUp);
    h.hold(0, 0, 100);
    EXPECT_TRUE(h.seen & StickPointer::kUp);
}
MINI_TEST(StickPointer, LeavingTheMenuLetsGo) {
    Hand h;
    h.hold(1, 0, 100);
    h.p.button(true, h.ms);
    h.hold(1, 0, 10);
    h.seen = 0;
    h.hold(1, 0, 5, false);
    EXPECT_TRUE((h.seen & StickPointer::kUp) && (h.seen & StickPointer::kHide) && !h.p.visible());
    EXPECT_TRUE(h.p.button(false, h.ms));           // its own release: not the keyboard's
    h.seen = 0; h.hold(1, 0, 500, false);           // in the race the stick shifts gears
    EXPECT_EQ(h.seen, 0u);
}
MINI_TEST_MAIN()
