// The rhythm of the frames on screen: with a 30 FPS cap on a 60 Hz panel every frame stays for two refreshes.
#include "mini_test.h"
#include "present_pacer.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace {
constexpr double kT = 1e9 / 60.0;

// Frames whose work ends at the given times (in refreshes); returns how long each stayed on screen.
struct Run {
    present_pacer::Pacer p;
    explicit Run(unsigned hold) { p.setHold(hold); }
    double clock = 0;
    uint32_t show(double ready) {
        clock = std::fmax(clock, ready);
        const uint32_t target = p.ready(static_cast<uint32_t>(clock));
        if (static_cast<int32_t>(target - static_cast<uint32_t>(clock)) > 0) clock = target;
        return p.queued(static_cast<uint32_t>(clock));
    }
};
}

MINI_TEST(PresentPacer, HoldFollowsTheCapAndThePanel) {
    EXPECT_EQ(present_pacer::holdFor(kT, 30), 2u);
    EXPECT_EQ(present_pacer::holdFor(1e9 / 59.3, 30), 2u);
    EXPECT_EQ(present_pacer::holdFor(1e9 / 120.0, 30), 4u);
    EXPECT_EQ(present_pacer::holdFor(kT, 0), 0u);              // no cap
    EXPECT_EQ(present_pacer::holdFor(kT, 60), 0u);             // every refresh: nothing to hold
    EXPECT_EQ(present_pacer::holdFor(1e9 / 50.0, 30), 0u);     // 30 does not divide this panel's rate
    EXPECT_EQ(present_pacer::holdFor(0, 30), 0u);              // rate not known yet
}

MINI_TEST(PresentPacer, UnevenWorkStillShowsEvenly) {
    Run r(2);
    // Same 30 FPS average, but the work ends up to 1.2 refreshes late.
    const double jitter[] = {0.1, 1.2, 0.2, 1.1, 0.5, 0.0, 0.9, 1.2};
    for (int i = 0; i < 10; ++i) r.show(10 + 2 * i + jitter[i % 8]);
    for (int i = 10; i < 100; ++i) EXPECT_EQ(r.show(10 + 2 * i + jitter[i % 8]), 2u);
}

MINI_TEST(PresentPacer, WithoutHoldTheSameWorkIsUneven) {
    Run r(0);
    const double jitter[] = {0.1, 1.2, 0.2, 1.1};
    int odd = 0;
    r.show(10);
    for (int i = 1; i < 100; ++i) odd += r.show(10 + 2 * i + jitter[i % 4]) != 2;
    EXPECT_TRUE(odd > 50);
}

MINI_TEST(PresentPacer, ALateFrameIsShownAtOnce) {
    Run r(2);
    r.show(10); r.show(12);
    EXPECT_EQ(r.show(17), 5u);   // waited for nothing: three refreshes late
    EXPECT_EQ(r.show(18), 2u);   // the next one was early and is held back
}

MINI_TEST(PresentPacer, DelayLeftByAHitchIsGivenBack) {
    Run r(2);
    for (int i = 0; i < 50; ++i) r.show(10 + 2 * i);
    r.show(10 + 2 * 50 + 3);     // one frame three refreshes late, the game itself did not stop
    int ones = 0, others = 0;
    for (int i = 51; i < 1500; ++i) {
        const uint32_t d = r.show(10 + 2 * i);
        if (d == 1) ++ones; else if (d != 2) ++others;
    }
    EXPECT_EQ(ones, 3);          // the three refreshes of delay, one at a time
    EXPECT_EQ(others, 0);
}

// Frames always waiting in line and a swap that now and then misses its refresh: no frame may be lost to it.
MINI_TEST(PresentPacer, AMissedRefreshIsMadeUpWhenFramesAreWaiting) {
    for (bool waiting : {false, true}) {
        present_pacer::Pacer p;
        p.setHold(2);
        uint32_t now = 100, first = 0, last = 0; int longest = 0, ones = 0;
        for (int i = 0; i < 1000; ++i) {
            now = p.ready(now, waiting ? 1 : 0);
            if (i % 10 == 9) ++now;                            // the swap was late by one refresh
            const uint32_t stayed = p.queued(now);
            if (!i) first = now;
            longest = std::max(longest, static_cast<int>(stayed)); ones += stayed == 1; last = now;
        }
        EXPECT_EQ(longest, 3);
        if (waiting) { EXPECT_TRUE(last - first <= 999 * 2 + 1); EXPECT_TRUE(ones >= 99); }
        else EXPECT_TRUE(last - first > 999 * 2 + 80);         // nothing in line: showing sooner would only move the gap
    }
}
MINI_TEST(PresentPacer, ALongStopIsNotMadeUpWithABurst) {
    present_pacer::Pacer p;
    p.setHold(2);
    uint32_t now = 100; p.queued(now);
    now = p.ready(now, 1) + 30; p.queued(now);                 // half a second lost
    int ones = 0;
    for (int i = 0; i < 100; ++i) { now = p.ready(now, 1); ones += p.queued(now) == 1; }
    EXPECT_TRUE(ones <= 2);
}

MINI_TEST(PresentPacer, CounterWrapsAround) {
    present_pacer::Pacer p;
    p.setHold(2);
    p.ready(0xFFFFFFFEu); p.queued(0xFFFFFFFEu);          // on screen at 0xFFFFFFFF
    EXPECT_EQ(p.ready(0xFFFFFFFFu), 0u);                   // may be queued once refresh 0 has passed
    EXPECT_EQ(p.queued(0u), 2u);
}

// A swap that returns only when the frame is on screen must not cost a refresh per frame.
MINI_TEST(PresentPacer, ASwapThatWaitsForTheScreenIsRecognised) {
    for (bool blocking : {false, true}) {
        present_pacer::Pacer p;
        present_pacer::SwapStyle style;
        p.setHold(2);
        uint32_t now = 100, last = 0, wrong = 0;
        for (int i = 0; i < 600; ++i) {
            const uint32_t target = p.ready(now);              // the work is always done early
            const bool held = target != now;
            const uint32_t before = target, onScreen = before + 1, after = blocking ? onScreen : before;
            p.queued(style.queuedAt(held, before, after));
            if (i > 100 && onScreen - last != 2) ++wrong;
            last = onScreen;
            now = after;
        }
        EXPECT_TRUE(style.blocks() == blocking);
        EXPECT_TRUE(wrong <= 3);                               // only the delay given back, never a steady error
    }
}

MINI_TEST(PresentPacer, RefreshIsMeasuredFromTheCounter) {
    present_pacer::RefreshMeter m;
    for (uint32_t s = 0; s < 400; s += 2) m.sample(1000 + s, static_cast<uint64_t>(5e9 + s * (1e9 / 59.5)));
    EXPECT_TRUE(std::fabs(m.periodNs() - 1e9 / 59.5) < 1000.0);
    present_pacer::RefreshMeter stuck;                      // a counter that does not move gives no rate
    for (int i = 0; i < 400; ++i) stuck.sample(7, static_cast<uint64_t>(5e9 + i * kT));
    EXPECT_EQ(stuck.periodNs(), 0.0);
}

MINI_TEST_MAIN()
