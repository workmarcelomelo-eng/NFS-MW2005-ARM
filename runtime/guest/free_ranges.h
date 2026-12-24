#pragma once
// Free address ranges of the game's heap: the lowest one that is large enough, without walking all of them. The plain
// walk took tens of milliseconds per allocation once streaming had left thousands of small holes. Same answers as the
// walk, so the game's blocks keep their addresses (tests/runtime/test_free_ranges.cpp).
#include <cstdint>
#include <map>
#include <set>

class FreeRanges {
    using Ranges = std::map<uint32_t, uint32_t>;   // address -> bytes
    Ranges ranges_;
    std::set<uint32_t> bySize_[32];                // addresses of the ranges of 2^k to 2^(k+1)-1 bytes
    static int sizeClass(uint32_t bytes) { return bytes ? 31 - __builtin_clz(bytes) : 0; }
public:
    using iterator = Ranges::const_iterator;
    iterator begin() const { return ranges_.begin(); }
    iterator end() const { return ranges_.end(); }
    iterator lower_bound(uint32_t address) const { return ranges_.lower_bound(address); }
    iterator find(uint32_t address) const { return ranges_.find(address); }
    void set(uint32_t address, uint32_t bytes) {
        const auto [at, fresh] = ranges_.emplace(address, bytes);
        if (!fresh) { bySize_[sizeClass(at->second)].erase(address); at->second = bytes; }
        bySize_[sizeClass(bytes)].insert(address);
    }
    void erase(iterator range) { bySize_[sizeClass(range->second)].erase(range->first); ranges_.erase(range); }
    void erase(uint32_t address) { const auto r = ranges_.find(address); if (r != ranges_.end()) erase(iterator(r)); }
    iterator firstFit(uint32_t bytes) const {
        // Every range of a larger class fits: the lowest address of each. In the request's own class, one by one, and
        // only as far as the best address found.
        uint64_t best = UINT64_MAX;
        const int own = sizeClass(bytes);
        for (int k = own + 1; k < 32; ++k) if (!bySize_[k].empty() && *bySize_[k].begin() < best) best = *bySize_[k].begin();
        for (uint32_t address : bySize_[own]) {
            if (address >= best) break;
            if (ranges_.find(address)->second >= bytes) { best = address; break; }
        }
        return best == UINT64_MAX ? ranges_.end() : ranges_.find(static_cast<uint32_t>(best));
    }
};
