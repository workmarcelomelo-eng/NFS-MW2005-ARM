// Remembered targets of indirect calls (runtime/guest/icall_cache.h).
#include "mini_test.h"
#include "icall_cache.h"

static IcallTarget at(uintptr_t a) { return reinterpret_cast<IcallTarget>(a); }

MINI_TEST(IcallCache, UnknownTargetIsNotFound) {
    static IcallTable t; uint64_t site[2] = {};
    EXPECT_TRUE(icallFind(site, t, 0x401000) == nullptr);
}
MINI_TEST(IcallCache, ASiteKeepsItsTwoLastTargets) {
    static IcallTable t; uint64_t site[2] = {};
    icallRemember(site, t, 0x401000, at(0x1000)); icallRemember(site, t, 0x402000, at(0x2000));
    EXPECT_TRUE(icallMatch(&site[0], 0x402000) == at(0x2000));
    EXPECT_TRUE(icallFind(site, t, 0x401000) == at(0x1000));
    EXPECT_TRUE(icallMatch(&site[0], 0x402000) == at(0x2000));   // alternating does not move them
}
MINI_TEST(IcallCache, OtherSitesFindItInTheTable) {
    static IcallTable t; uint64_t a[2] = {}, b[2] = {};
    icallRemember(a, t, 0x401000, at(0x1000));
    EXPECT_TRUE(icallFind(b, t, 0x401000) == at(0x1000));
    EXPECT_TRUE(icallMatch(&b[0], 0x401000) == at(0x1000));
}
MINI_TEST(IcallCache, ACollisionNeverReturnsTheWrongTarget) {
    static IcallTable t; uint64_t a[2] = {}, b[2] = {};
    uint32_t other = 0x401001; while (IcallTable::slot(other) != IcallTable::slot(0x401000)) ++other;
    icallRemember(a, t, 0x401000, at(0x1000)); icallRemember(a, t, other, at(0x3000));
    EXPECT_TRUE(icallFind(b, t, 0x401000) == nullptr);
    EXPECT_TRUE(icallFind(b, t, other) == at(0x3000));
}
MINI_TEST(IcallCache, AddressesAbove4GbAreNotKept) {
    static IcallTable t; uint64_t site[2] = {};
    icallRemember(site, t, 0x401000, at(0xaaaab7a712e0ull));
    EXPECT_TRUE(icallFind(site, t, 0x401000) == nullptr);
    EXPECT_TRUE(icallMatch(&site[0], 0x401000) == nullptr);
}
MINI_TEST_MAIN()
