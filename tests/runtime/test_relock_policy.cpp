// Which texture locks may skip the render thread (runtime/common/relock_policy.h).
#include "mini_test.h"
#include "relock_policy.h"

static RelockQuery argb() { RelockQuery q; q.format = 21; return q; }

MINI_TEST(Relock, FirstLockThenReadBackThenRetained) {
    RelockQuery q = argb();
    EXPECT_EQ(int(relockPath(q)), int(RelockPath::Fresh));
    q.touched = true;
    EXPECT_EQ(int(relockPath(q)), int(RelockPath::ReadBack));
    q.retained = true;
    EXPECT_EQ(int(relockPath(q)), int(RelockPath::Retained));
}
MINI_TEST(Relock, OtherWritersStaySynchronous) {
    for (int retained = 0; retained < 2; ++retained) {
        RelockQuery q = argb(); q.touched = true; q.retained = retained != 0;
        RelockQuery a = q; a.escaped = true;       EXPECT_EQ(int(relockPath(a)), int(RelockPath::Sync));
        RelockQuery b = q; b.renderTarget = true;  EXPECT_EQ(int(relockPath(b)), int(RelockPath::Sync));
        RelockQuery c = q; c.wholeLevel = false;   EXPECT_EQ(int(relockPath(c)), int(RelockPath::Sync));
    }
}
MINI_TEST(Relock, OnlyFourByteFormats) {
    for (uint32_t f : {21u, 22u, 32u, 33u}) EXPECT_EQ(int(relockFormat(f)), 1);
    for (uint32_t f : {20u, 23u, 28u, 50u, 113u, 0x31545844u}) { RelockQuery q; q.format = f; EXPECT_EQ(int(relockPath(q)), int(RelockPath::Sync)); }
}

MINI_TEST_MAIN()
