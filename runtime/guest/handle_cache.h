// Guest handle -> what the host keeps for it: a direct-mapped cache in front of the map of D3D9 objects. Retiring a
// handle invalidates its own slot only. (One counter for all handles emptied the whole cache at every release: while the
// city streams, the game thread searched the map for hundreds of handles again in each frame.)
#pragma once
#include <atomic>
#include <cstdint>

constexpr uint32_t handleSlots = 2048;
inline uint32_t handleSlot(uint32_t address) { return (address * 0x9E3779B1u) >> 21; }   // top 11 bits

class HandleEpochs {
public:
    uint32_t of(uint32_t address) const { return at_[handleSlot(address)].load(std::memory_order_acquire); }
    void retire(uint32_t address) { at_[handleSlot(address)].fetch_add(1, std::memory_order_release); }
private:
    std::atomic<uint32_t> at_[handleSlots]{};
};

template <class V>
class HandleCache {
public:
    bool find(const HandleEpochs& epochs, uint32_t address, V& value) const {
        const Entry& e = entries_[handleSlot(address)];
        if (!address || e.address != address || e.epoch != epochs.of(address)) return false;
        value = e.value;
        return true;
    }
    // epoch: read before the handle was looked up, so a handle retired meanwhile is not taken for a live one.
    void put(uint32_t address, uint32_t epoch, V value) { entries_[handleSlot(address)] = {address, epoch, value}; }
private:
    struct Entry { uint32_t address; uint32_t epoch; V value; };
    Entry entries_[handleSlots]{};
};
