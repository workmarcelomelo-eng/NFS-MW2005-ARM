// The queue that carries GL commands from the render thread to the GL thread (runtime/d3d9_gles/gl_command_queue.h).
#include "mini_test.h"
#include "gl_command_queue.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

// Starts the queue with the test as recording thread; stops it at the end of the scope.
struct Running {
    bool ok;
    explicit Running(size_t bytes = 1 << 16) { ok = glq::start(bytes, [] { return true; }, [] {}); }
    ~Running() { glq::stop(); }
};

MINI_TEST(GlQueue, RunsInPlaceWhenOff) {
    const auto self = std::this_thread::get_id();
    std::thread::id ran;
    glq::post([&ran] { ran = std::this_thread::get_id(); });
    EXPECT_TRUE(ran == self);
    EXPECT_FALSE(glq::recording());
}

MINI_TEST(GlQueue, RunsOnTheOtherThreadInOrder) {
    std::vector<int> seen;
    std::thread::id ran;
    {
        Running q;
        EXPECT_TRUE(q.ok);
        EXPECT_TRUE(glq::recording());
        auto* s = &seen; auto* r = &ran;
        for (int i = 0; i < 50000; ++i) glq::post([s, i] { s->push_back(i); });   // many times around the ring
        glq::post([r] { *r = std::this_thread::get_id(); });
    }
    EXPECT_EQ(seen.size(), size_t(50000));
    bool ordered = true;
    for (size_t i = 0; i < seen.size(); ++i) ordered = ordered && seen[i] == static_cast<int>(i);
    EXPECT_TRUE(ordered);
    EXPECT_TRUE(ran != std::this_thread::get_id());
}

MINI_TEST(GlQueue, DataIsCopiedWhenPosted) {
    int wrong = 0;
    {
        Running q;
        auto* w = &wrong;
        std::vector<uint8_t> buf;
        for (int i = 0; i < 3000; ++i) {   // sizes from 1 byte to more than the ring holds (those wait)
            buf.assign(i % 100 == 99 ? 200000 : 1 + (i * 37) % 5000, static_cast<uint8_t>(i));
            const size_t n = buf.size();
            glq::postData(buf.data(), n, [w, n, i](const void* p) {
                const uint8_t* b = static_cast<const uint8_t*>(p);
                for (size_t k = 0; k < n; ++k) if (b[k] != static_cast<uint8_t>(i)) { ++*w; break; }
            });
            std::memset(buf.data(), 0xEE, n);   // the caller reuses its memory at once
        }
    }
    EXPECT_EQ(wrong, 0);
}

MINI_TEST(GlQueue, DataPointerIsAligned) {
    uintptr_t bits = 0;
    {
        Running q;
        auto* b = &bits;
        const char data[7] = {};
        for (int i = 0; i < 100; ++i) glq::postData(data, 1 + i % 7, [b](const void* p) { *b |= reinterpret_cast<uintptr_t>(p) & 15u; });
    }
    EXPECT_EQ(bits, uintptr_t(0));
}

MINI_TEST(GlQueue, CallReturnsAfterEverythingBefore) {
    Running q;
    int value = 0; auto* v = &value;
    for (int i = 0; i < 10; ++i) glq::post([v] { std::this_thread::sleep_for(std::chrono::milliseconds(1)); ++*v; });
    EXPECT_EQ(glq::call([v] { return *v * 2; }), 20);
    EXPECT_EQ(value, 10);
}

MINI_TEST(GlQueue, FlushRunsAShortBatch) {
    Running q;
    static std::atomic<bool> ran; ran = false;
    glq::post([] { ran = true; });
    glq::flush();
    for (int i = 0; i < 2000 && !ran; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    EXPECT_TRUE(ran.load());
}

MINI_TEST(GlQueue, OtherThreadsRunInPlace) {
    Running q;
    bool rec = true; std::thread::id ran, self;
    std::thread t([&] { rec = glq::recording(); self = std::this_thread::get_id(); glq::post([&ran] { ran = std::this_thread::get_id(); }); });
    t.join();
    EXPECT_FALSE(rec);
    EXPECT_TRUE(ran == self);
}

MINI_TEST(GlQueue, FailedStartLeavesItOff) {
    EXPECT_FALSE(glq::start(1 << 16, [] { return false; }, [] {}));
    EXPECT_FALSE(glq::recording());
    Running again;   // and it can be started afterwards
    EXPECT_TRUE(again.ok);
}

MINI_TEST(GlQueue, ClientVertexSpan) {
    // 10 vertices of 24 bytes: position at 0 (12 bytes), colour at 12 (4), uv at 16 (8).
    uint8_t mem[240];
    const glq::ClientAttrib a[3] = {{mem, 24, 12}, {mem + 12, 24, 4}, {mem + 16, 24, 8}};
    const uint8_t* lo = nullptr; size_t n = 0;
    EXPECT_TRUE(glq::clientSpan(a, 3, 0, 10, lo, n));
    EXPECT_TRUE(lo == mem); EXPECT_EQ(n, size_t(240));
    EXPECT_TRUE(glq::clientSpan(a, 3, 4, 2, lo, n));
    EXPECT_TRUE(lo == mem + 96); EXPECT_EQ(n, size_t(48));
    const glq::ClientAttrib packed[1] = {{mem, 0, 8}};   // stride 0 = tightly packed
    EXPECT_TRUE(glq::clientSpan(packed, 1, 0, 3, lo, n));
    EXPECT_EQ(n, size_t(24));
}

MINI_TEST(GlQueue, ClientVertexSpanRefusesUnrelatedArrays) {
    static uint8_t mem[4 << 20];
    const glq::ClientAttrib a[2] = {{mem, 12, 12}, {mem + (3 << 20), 12, 12}};
    const uint8_t* lo = nullptr; size_t n = 0;
    EXPECT_FALSE(glq::clientSpan(a, 2, 0, 4, lo, n));
    EXPECT_FALSE(glq::clientSpan(a, 0, 0, 4, lo, n));
}

MINI_TEST(GlQueue, HighestIndex) {
    const uint16_t s[4] = {3, 9, 1, 65535}; const uint32_t l[3] = {70000, 2, 5};
    EXPECT_EQ(glq::highestIndex(s, 3, 2), uint32_t(9));
    EXPECT_EQ(glq::highestIndex(s, 4, 2), uint32_t(65535));
    EXPECT_EQ(glq::highestIndex(l, 3, 4), uint32_t(70000));
}
MINI_TEST_MAIN()
