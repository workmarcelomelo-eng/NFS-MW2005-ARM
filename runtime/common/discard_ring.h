#pragma once
// D3DLOCK_DISCARD on a dynamic vertex buffer: the game does not want the old contents, only room to write, while draws
// already issued go on reading the old ones. The game's particles do this ~26 times per frame on one 98 KB buffer to
// write a few hundred bytes. Written in place, each of those writes made the driver copy the whole buffer first, 126 us
// apiece on the Mali-G52. Here every version goes to bytes of a larger storage that nothing has used yet; at its end the
// storage is renewed (glBufferData), which leaves the old one to the draws that still read it.
//
// No GL in here: the host test (tests/runtime/test_discard_ring.cpp) runs it as it is.
#include <algorithm>
#include <cstdint>

class DiscardRing {
public:
    static constexpr uint32_t kAlign = 64;
    explicit DiscardRing(uint32_t bufferBytes) : m_size(std::max(1u << 20, 4 * align(bufferBytes))), m_next(m_size) {}
    uint32_t size() const { return m_size; }
    uint32_t base() const { return m_base; }   // where the current version starts
    // Room for a version of `bytes` bytes (at most the buffer's). true: the storage has to be renewed before writing.
    bool place(uint32_t bytes) {
        const uint32_t n = align(bytes);
        const bool renew = n > m_size - m_next;
        m_base = renew ? 0 : m_next;
        m_next = m_base + n;
        return renew;
    }
private:
    static uint32_t align(uint32_t n) { return (n + kAlign - 1) & ~(kAlign - 1); }
    uint32_t m_size, m_next, m_base = 0;
};
