#pragma once
// Targets of indirect calls that were already resolved (see NFS_ICALL_RESOLVE in arm64_guest.h).
// An entry is one word, VA << 32 | function address, so that threads never see half of one. A function that does not
// fit in 32 bits is not remembered.
#include <cstdint>

typedef void (*IcallTarget)(void);

struct IcallTable {
    static constexpr uint32_t bits = 12;
    uint64_t entry[1u << bits] = {};
    static uint32_t slot(uint32_t va) { return (va * 0x9e3779b1u) >> (32 - bits); }
};

inline IcallTarget icallMatch(const uint64_t* at, uint32_t va) {
    const uint64_t e = __atomic_load_n(at, __ATOMIC_RELAXED);
    return uint32_t(e >> 32) == va ? reinterpret_cast<IcallTarget>(uintptr_t(uint32_t(e))) : nullptr;
}

// The new target becomes the site's first entry, the first becomes the second.
inline void icallSite(uint64_t* site, uint64_t e) {
    __atomic_store_n(&site[1], __atomic_load_n(&site[0], __ATOMIC_RELAXED), __ATOMIC_RELAXED);
    __atomic_store_n(&site[0], e, __ATOMIC_RELAXED);
}

inline IcallTarget icallFind(uint64_t* site, const IcallTable& table, uint32_t va) {
    if (IcallTarget fn = icallMatch(&site[1], va)) return fn;   // stays there: two alternating targets need no writes
    const uint64_t e = __atomic_load_n(&table.entry[IcallTable::slot(va)], __ATOMIC_RELAXED);
    if (uint32_t(e >> 32) != va || !uint32_t(e)) return nullptr;
    icallSite(site, e);
    return reinterpret_cast<IcallTarget>(uintptr_t(uint32_t(e)));
}

inline void icallRemember(uint64_t* site, IcallTable& table, uint32_t va, IcallTarget fn) {
    const uint64_t address = reinterpret_cast<uintptr_t>(fn);
    if (!va || !address || address >> 32) return;
    const uint64_t e = uint64_t(va) << 32 | address;
    __atomic_store_n(&table.entry[IcallTable::slot(va)], e, __ATOMIC_RELAXED);
    icallSite(site, e);
}
