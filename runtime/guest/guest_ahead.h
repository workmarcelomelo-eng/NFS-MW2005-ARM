/* Memory asked for ahead of time (config/ahead.txt). The game walks lists of scenery and of draws whose objects are all
 * over its heap; on the Cortex-A53 60 to 80% of the time of those functions went to about a dozen loads waiting for
 * memory (docs/PERFORMANCE.md, section 39). These calls sit at the head of the loops and touch what the next turns will
 * read. They only read what those turns read anyway, and change nothing: no register, no flag, no guest memory. */
#ifndef NFS_GUEST_AHEAD_H
#define NFS_GUEST_AHEAD_H
static inline uint32_t nfs_ahead_word(uint32_t va) { return *(const recomp_u32_una*)ADDR(va); }
static inline void nfs_ahead_line(uint32_t va) { __builtin_prefetch((const void*)ADDR(va)); }

/* sub_006E0200, the sorted draws: at = this turn's entry {draw, key}. A draw (0x44 bytes) names its mesh, its texture
 * slot (kind 0 only), its matrix and its light. */
static inline void nfs_ahead_draws(uint32_t at, uint32_t list, uint32_t count) {
    const uint32_t left = count - ((at - list) >> 3);
    if (left > 3) { const uint32_t d = 0x93E878u + 0x44u * nfs_ahead_word(at + 24); nfs_ahead_line(d); nfs_ahead_line(d + 0x3C); }
    if (left > 2) {
        const uint32_t d = 0x93E878u + 0x44u * nfs_ahead_word(at + 16);
        if (!nfs_ahead_word(d + 4)) { nfs_ahead_line(nfs_ahead_word(d) + 0x3C); nfs_ahead_line(nfs_ahead_word(d + 8)); }
        nfs_ahead_line(nfs_ahead_word(d + 0x1C));
    }
    if (left > 1) {
        const uint32_t d = 0x93E878u + 0x44u * nfs_ahead_word(at + 8);
        if (!nfs_ahead_word(d + 4)) nfs_ahead_line(nfs_ahead_word(nfs_ahead_word(d + 8)) + 0x28);
    }
}
/* sub_00729640 and its twin: a node's list of 16-bit numbers, >= 0 for an object (64 bytes), < 0 for another node. */
static inline void nfs_ahead_scenery(uint32_t at, uint32_t node, uint32_t scene) {
    const uint32_t end = node + 0x1Au + 2u * (nfs_ahead_word(node + 0x18) & 0xFFFFu);
    if (at + 6 < end) {
        const int32_t n = (int16_t)*(const uint16_t*)ADDR(at + 6);
        nfs_ahead_line(n >= 0 ? nfs_ahead_word(scene + 0x20) + 64u * (uint32_t)n + 0x18u : nfs_ahead_word(scene + 0x28) - 36u * (uint32_t)n);
    }
    if (at + 2 < end) {
        const int32_t n = (int16_t)*(const uint16_t*)ADDR(at + 2);
        if (n >= 0) {
            const int32_t kind = (int32_t)nfs_ahead_word(nfs_ahead_word(scene + 0x20) + 64u * (uint32_t)n + 0x3Cu) >> 16;
            nfs_ahead_line(nfs_ahead_word(scene + 0x18) + 72u * (uint32_t)kind + 0x28u);
        }
    }
}
/* sub_00723FA0, the visible objects of a view: {model | 2 bits, matrix or 0, object}, 12 bytes each. */
static inline void nfs_ahead_models(uint32_t at, uint32_t end) {
    if (at + 36 < end) {
        nfs_ahead_line((nfs_ahead_word(at + 36) & ~3u) + 8u);
        nfs_ahead_line(nfs_ahead_word(at + 40));
        nfs_ahead_line(nfs_ahead_word(at + 44) + 0x18u);
    }
    if (at + 24 < end) { const uint32_t m = nfs_ahead_word((nfs_ahead_word(at + 24) & ~3u) + 0xCu); if (m) nfs_ahead_line(m); }
    if (at + 12 < end) {
        const uint32_t m = nfs_ahead_word((nfs_ahead_word(at + 12) & ~3u) + 0xCu);
        if (m) nfs_ahead_line(nfs_ahead_word(m) + 0x10u);
    }
}
/* sub_006DA9B0, the parts of a model (0x68 bytes each): the first texture of the next one. */
static inline void nfs_ahead_texture(uint32_t textures, uint32_t part, uint32_t index, uint32_t model) {
    if (index + 1 < nfs_ahead_word(model + 0x10))
        nfs_ahead_line(nfs_ahead_word(textures + 8u * *(const uint8_t*)ADDR(part + 0x68u + 0x18u) + 4u) + 0x24u);
}
#endif
