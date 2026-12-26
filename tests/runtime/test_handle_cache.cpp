// runtime/guest/handle_cache.h: a retired handle loses its own shortcut and nobody else's.
#include "handle_cache.h"
#include <cstdio>
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
int main() {
    static HandleEpochs epochs;
    static HandleCache<int*> cache;
    int a = 0, b = 0, c = 0; int* out = nullptr;
    const uint32_t A = 0x20001000, B = 0x20002000;
    CHECK(!cache.find(epochs, A, out));
    CHECK(!cache.find(epochs, 0, out));            // an empty slot is not handle 0
    uint32_t e = epochs.of(A); cache.put(A, e, &a); e = epochs.of(B); cache.put(B, e, &b);
    CHECK(cache.find(epochs, A, out) && out == &a);
    epochs.retire(A);
    CHECK(!cache.find(epochs, A, out));
    CHECK(handleSlot(A) != handleSlot(B) && cache.find(epochs, B, out) && out == &b);
    cache.put(A, epochs.of(A), &c);                // another object at the same handle
    CHECK(cache.find(epochs, A, out) && out == &c);
    e = epochs.of(A); epochs.retire(A); cache.put(A, e, &a);   // retired while it was being looked up
    CHECK(!cache.find(epochs, A, out));
    uint32_t D = A + 4; while (handleSlot(D) != handleSlot(A)) D += 4;
    cache.put(A, epochs.of(A), &a); cache.put(D, epochs.of(D), &b);   // two handles in one slot: the last one stays
    CHECK(!cache.find(epochs, A, out) && cache.find(epochs, D, out) && out == &b);
    epochs.retire(A);                              // its neighbour is looked up again, never wrong
    CHECK(!cache.find(epochs, D, out));
    return bad != 0;
}
