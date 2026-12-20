#pragma once
// The producer's side of a single-producer ring: which commands the consumer may see.
//
// Publishing every command costs the game thread a store-release each time, and an in-order core waits there until
// the command's own (cold) cache lines are written: 6.7% of the thread's time in a race (docs/PERFORMANCE.md, 16).
// Commands are therefore handed over in batches. Whoever waits for the consumer must publish() first.
#include <atomic>
#include <cstdint>

struct RingHead {
    static constexpr uint32_t batch = 32;
    alignas(64) std::atomic<uint32_t> published{0};   // read by the consumer
    alignas(64) uint32_t next = 0;                    // producer only: the next slot to write
    uint32_t seenTail = 0;                            // producer only: last tail it saw

    // Room for one more command in a ring of `size` slots. Reads the consumer's tail only when the last one seen is too old.
    bool hasRoom(const std::atomic<uint32_t>& tail, uint32_t size) {
        if (next - seenTail < size) return true;
        seenTail = tail.load(std::memory_order_acquire);
        return next - seenTail < size;
    }
    // The command in slot `next` is complete. true: it was handed over now (with the ones before it).
    bool commit(bool urgent) {
        ++next;
        if (!urgent && next % batch != 0) return false;
        publish();
        return true;
    }
    void publish() { published.store(next, std::memory_order_release); }
};
