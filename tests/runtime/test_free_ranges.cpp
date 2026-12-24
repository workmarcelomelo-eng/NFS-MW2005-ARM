// The free list of the game's heap (runtime/guest/free_ranges.h) must give the very addresses the plain search gave: the
// first free range that is large enough, lowest address first.
#include "mini_test.h"
#include "free_ranges.h"
#include <chrono>
#include <map>
#include <random>
#include <vector>

struct Plain {   // the search as it was
    std::map<uint32_t, uint32_t> f;
    uint32_t firstFit(uint32_t n) const { for (auto& r : f) if (r.second >= n) return r.first; return 0; }
};

MINI_TEST(FreeRanges, SameAnswerAsThePlainSearch) {
    std::mt19937 rng(7);
    Plain plain; FreeRanges fast;
    for (int step = 0; step < 60000; ++step) {
        const uint32_t at = 16 * (1 + rng() % 4000), size = 16u << (rng() % 12), bytes = size + 16 * (rng() % 9);
        if (rng() % 3) { plain.f[at] = bytes; fast.set(at, bytes); }
        else { plain.f.erase(at); fast.erase(at); }
        const uint32_t want = 16 * (1 + rng() % 6000);
        const auto found = fast.firstFit(want);
        EXPECT_EQ(found == fast.end() ? 0u : found->first, plain.firstFit(want));
    }
    EXPECT_TRUE(std::equal(fast.begin(), fast.end(), plain.f.begin(), plain.f.end()));
}
MINI_TEST(FreeRanges, ExactSizesAndTheLargestRange) {
    FreeRanges f;
    f.set(0x1000, 0x40); f.set(0x2000, 0x7f); f.set(0x3000, 0x80); f.set(0x4000, 0xffffffffu);
    EXPECT_EQ(f.firstFit(0x40)->first, 0x1000u);
    EXPECT_EQ(f.firstFit(0x41)->first, 0x2000u);
    EXPECT_EQ(f.firstFit(0x80)->first, 0x3000u);
    EXPECT_EQ(f.firstFit(0xffffffffu)->first, 0x4000u);
    f.erase(0x4000);
    EXPECT_TRUE(f.firstFit(0x81) == f.end());
}
// Many small holes before the first one that fits: what made a load stop the game for over a second.
MINI_TEST(FreeRanges, ManySmallHolesDoNotSlowTheSearch) {
    FreeRanges f; Plain p;
    for (uint32_t i = 1; i <= 40000; ++i) { f.set(i * 256, 64); p.f[i * 256] = 64; }
    f.set(0x10000000, 1 << 20); p.f[0x10000000] = 1 << 20;
    auto time = [](auto&& search) {
        const auto t = std::chrono::steady_clock::now(); uint64_t sum = 0;
        for (int i = 0; i < 200; ++i) sum += search();
        EXPECT_EQ(sum, 200ull * 0x10000000);
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
    };
    const double slow = time([&] { return p.firstFit(4096); }), quick = time([&] { return f.firstFit(4096)->first; });
    EXPECT_TRUE(quick * 50 < slow);
}
MINI_TEST_MAIN()
