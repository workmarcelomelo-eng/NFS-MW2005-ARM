// Accepting a quick play race while its draw still spins (runtime/common/quick_play.h).
#include "mini_test.h"
#include "quick_play.h"
#include <cstdint>
#include <map>

static std::map<uint32_t, uint32_t> mem;
static uint32_t rd(uint32_t a) { return mem[a]; }
static void wr(uint32_t a, uint32_t v) { mem[a] = v; }
static const uint32_t S = 0x1000;

// Two circular lists (cars at +0x2C, tracks at +0x38) with three nodes each; `car` and `track` are on screen.
static void screen(uint32_t car, uint32_t track, uint32_t left) {
    mem.clear();
    wr(S + 0x2C, 0x2000); wr(0x2000, 0x2010); wr(0x2010, 0x2020); wr(0x2020, S + 0x2C);
    wr(S + 0x38, 0x3000); wr(0x3000, 0x3010); wr(0x3010, 0x3020); wr(0x3020, S + 0x38);
    wr(S + 0x34, car); wr(S + 0x40, track); wr(S + 0x5C, left);
}

MINI_TEST(QuickPlay, AcceptMidDrawKeepsWhatIsOnScreen) {
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t car = 0x2000 + 16 * i, track = 0x3020 - 16 * i;
        screen(car, track, 17);
        EXPECT_EQ(quick_play_finish_draw(0xE1FDE1D1u, S, rd, wr), 1);
        EXPECT_EQ(rd(S + 0x5C), 1u);
        uint32_t c = rd(rd(S + 0x34)); if (c == S + 0x2C) c = rd(c);
        uint32_t t = rd(rd(S + 0x40)); if (t == S + 0x38) t = rd(t);
        EXPECT_EQ(c, car); EXPECT_EQ(t, track);
    }
}
MINI_TEST(QuickPlay, NothingElseIsTouched) {
    screen(0x2010, 0x3010, 0);
    EXPECT_EQ(quick_play_finish_draw(0xE1FDE1D1u, S, rd, wr), 0);   // draw over: the game's own path
    screen(0x2010, 0x3010, 9);
    EXPECT_EQ(quick_play_finish_draw(0xC98356BAu, S, rd, wr), 0);   // a draw step
    EXPECT_EQ(quick_play_finish_draw(0x406415E3u, S, rd, wr), 0);
    EXPECT_EQ(rd(S + 0x5C), 9u); EXPECT_EQ(rd(S + 0x34), 0x2010u); EXPECT_EQ(rd(S + 0x40), 0x3010u);
}
MINI_TEST(QuickPlay, PositionOutsideTheListIsLeftAlone) {
    screen(0x9990, 0x3010, 9);
    EXPECT_EQ(quick_play_finish_draw(0xE1FDE1D1u, S, rd, wr), 1);
    EXPECT_EQ(rd(S + 0x34), 0x9990u); EXPECT_EQ(rd(S + 0x5C), 1u);
}

MINI_TEST_MAIN()
