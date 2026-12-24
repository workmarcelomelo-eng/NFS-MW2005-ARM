// Where a dynamic vertex buffer's versions go (runtime/common/discard_ring.h): no version may touch bytes that an earlier
// draw can still be reading, unless the storage was renewed in between.
#include "mini_test.h"
#include "discard_ring.h"
#include <random>
#include <vector>

MINI_TEST(DiscardRing, VersionsNeverOverlapBetweenRenewals) {
    std::mt19937 rng(3);
    DiscardRing ring(98544);
    std::vector<uint8_t> used(ring.size(), 0);
    int renewals = 0;
    for (int i = 0; i < 20000; ++i) {
        const uint32_t end = rng() % 50 == 0 ? 98544 : 96 * (1 + rng() % 40);
        if (ring.place(end)) { std::fill(used.begin(), used.end(), uint8_t(0)); ++renewals; }
        EXPECT_EQ(ring.base() % DiscardRing::kAlign, 0u);
        ASSERT_TRUE(ring.base() + end <= ring.size());
        for (uint32_t b = ring.base(); b < ring.base() + end; ++b) { if (used[b]) { EXPECT_TRUE(false); return; } used[b] = 1; }
    }
    EXPECT_TRUE(renewals > 1);
    EXPECT_TRUE(renewals < 200);   // the point: thousands of versions, few new storages
}
MINI_TEST(DiscardRing, TheFirstVersionAsksForStorage) {
    DiscardRing ring(4096);
    EXPECT_TRUE(ring.place(4096));
    EXPECT_FALSE(ring.place(4096));
    EXPECT_TRUE(ring.base() >= 4096u);
}
MINI_TEST(DiscardRing, HoldsAtLeastFourWholeVersions) {
    DiscardRing ring(3u << 20);
    EXPECT_TRUE(ring.place(3u << 20));
    for (int i = 0; i < 3; ++i) EXPECT_FALSE(ring.place(3u << 20));
    EXPECT_TRUE(ring.place(3u << 20));
    EXPECT_EQ(ring.base(), 0u);
}
MINI_TEST_MAIN()
