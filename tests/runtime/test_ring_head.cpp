// When the render thread may see the game thread's commands (runtime/guest/ring_head.h).
#include "mini_test.h"
#include "ring_head.h"

MINI_TEST(RingHead, CommandsAreHandedOverInBatches) {
    RingHead h;
    for (uint32_t i = 1; i < RingHead::batch; ++i) EXPECT_FALSE(h.commit(false));
    EXPECT_EQ(h.published.load(), 0u);
    EXPECT_TRUE(h.commit(false));
    EXPECT_EQ(h.published.load(), RingHead::batch);
}

MINI_TEST(RingHead, AnUrgentCommandTakesTheOnesBeforeItAlong) {
    RingHead h;
    h.commit(false); h.commit(false);
    EXPECT_TRUE(h.commit(true));
    EXPECT_EQ(h.published.load(), 3u);
}

MINI_TEST(RingHead, PublishHandsOverWhatIsLeft) {
    RingHead h;
    h.commit(false);
    h.publish();
    EXPECT_EQ(h.published.load(), 1u);
}

MINI_TEST(RingHead, RoomFollowsTheConsumer) {
    RingHead h; std::atomic<uint32_t> tail{0};
    for (int i = 0; i < 4; ++i) { EXPECT_TRUE(h.hasRoom(tail, 4)); h.commit(false); }
    EXPECT_FALSE(h.hasRoom(tail, 4));
    tail = 1;
    EXPECT_TRUE(h.hasRoom(tail, 4)); h.commit(false);
    EXPECT_FALSE(h.hasRoom(tail, 4));
}

MINI_TEST(RingHead, CountersMayWrapAround) {
    RingHead h; h.next = h.seenTail = 0xFFFFFFFEu; std::atomic<uint32_t> tail{0xFFFFFFFEu};
    for (int i = 0; i < 4; ++i) { EXPECT_TRUE(h.hasRoom(tail, 4)); h.commit(false); }
    EXPECT_FALSE(h.hasRoom(tail, 4));
    tail = 2u;
    EXPECT_TRUE(h.hasRoom(tail, 4));
}
MINI_TEST_MAIN()
