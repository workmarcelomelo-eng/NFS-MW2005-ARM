// Reader for the EA texture pack (.tpk) used by the XtendedInput mod for its button icons
// (GLOBAL\XtendedInputButtons.tpk). Only the directory and DXT5 decoding are here; the runtime picks entries by name.
//
// Layout, as verified on XtendedInputButtons.tpk (4231552 bytes, 192 entries):
//   directory: 192 records of 124 bytes, starting at offset 0x6E8, sorted by key
//     +0x00  name, ASCII, NUL padded to 24 bytes
//     +0x18  u32 key (sorted ascending; the game's hash of the name)
//     +0x2C  u32 total size of the mip chain
//     +0x34  u32 size of the base level
//     +0x38  u16 width, u16 height
//     +0x3C  format bytes (07 07 26 00 for the icons: DXT5, 8 mip levels)
//   data: the mip chains follow in directory order, the last one ending at the end of the file
//         (data start = file size - entries * 21872). A 128x128 DXT5 mip chain is 21872 bytes.
#ifndef NFSMW_TPK_DIR_H
#define NFSMW_TPK_DIR_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace tpk {

struct Entry {
    std::string name;
    uint32_t key = 0;
    uint32_t mipChainSize = 0;
    uint32_t baseSize = 0;
    uint16_t width = 0;
    uint16_t height = 0;
    size_t dataOffset = 0;  // offset of the base level in the file
};

inline uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
inline uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

// Parses the directory. Returns false if the file is too small or the layout does not match.
inline bool parse(const uint8_t* data, size_t size, size_t entryCount, std::vector<Entry>& out) {
    constexpr size_t kDirStart = 0x6E8, kStride = 124, kNameLen = 24;
    constexpr size_t kMipChain128Dxt5 = 21872;
    out.clear();
    if (size < kDirStart + entryCount * kStride) return false;
    const size_t total = entryCount * kMipChain128Dxt5;
    if (total > size) return false;
    const size_t dataStart = size - total;
    out.reserve(entryCount);
    for (size_t k = 0; k < entryCount; ++k) {
        const uint8_t* rec = data + kDirStart + k * kStride;
        Entry e;
        size_t len = 0;
        while (len < kNameLen && rec[len] != 0) ++len;
        e.name.assign(reinterpret_cast<const char*>(rec), len);
        e.key = readU32(rec + 0x18);
        e.mipChainSize = readU32(rec + 0x2C);
        e.baseSize = readU32(rec + 0x34);
        e.width = readU16(rec + 0x38);
        e.height = readU16(rec + 0x3A);
        e.dataOffset = dataStart + k * kMipChain128Dxt5;
        out.push_back(std::move(e));
    }
    return true;
}

inline const Entry* find(const std::vector<Entry>& entries, const std::string& name) {
    for (const Entry& e : entries)
        if (e.name == name) return &e;
    return nullptr;
}

// Decodes a DXT5 base level (w x h, multiples of 4) to RGBA8, rows top to bottom.
inline bool decodeDxt5(const uint8_t* src, size_t srcSize, uint32_t w, uint32_t h, std::vector<uint8_t>& rgba) {
    if (w % 4 || h % 4 || !w || !h) return false;
    const size_t blocks = static_cast<size_t>(w / 4) * (h / 4);
    if (srcSize < blocks * 16) return false;
    rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    auto rgb565 = [](uint16_t c, uint8_t out[3]) {
        const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
        out[0] = static_cast<uint8_t>(r * 255 / 31);
        out[1] = static_cast<uint8_t>(g * 255 / 63);
        out[2] = static_cast<uint8_t>(b * 255 / 31);
    };
    for (uint32_t by = 0; by < h / 4; ++by) {
        for (uint32_t bx = 0; bx < w / 4; ++bx) {
            const uint8_t* blk = src + (static_cast<size_t>(by) * (w / 4) + bx) * 16;
            const int a0 = blk[0], a1 = blk[1];
            uint8_t alpha[8];
            alpha[0] = static_cast<uint8_t>(a0);
            alpha[1] = static_cast<uint8_t>(a1);
            if (a0 > a1) {  // 8-value mode: six steps between the end values
                for (int i = 1; i <= 6; ++i) alpha[i + 1] = static_cast<uint8_t>(((7 - i) * a0 + i * a1) / 7);
            } else {        // 6-value mode: four steps, then 0 and 255
                for (int i = 1; i <= 4; ++i) alpha[i + 1] = static_cast<uint8_t>(((5 - i) * a0 + i * a1) / 5);
                alpha[6] = 0;
                alpha[7] = 255;
            }
            uint64_t abits = 0;
            for (int i = 0; i < 6; ++i) abits |= static_cast<uint64_t>(blk[2 + i]) << (8 * i);
            uint8_t col[4][3];
            rgb565(readU16(blk + 8), col[0]);
            rgb565(readU16(blk + 10), col[1]);
            for (int i = 0; i < 3; ++i) {
                col[2][i] = static_cast<uint8_t>((2 * col[0][i] + col[1][i]) / 3);
                col[3][i] = static_cast<uint8_t>((col[0][i] + 2 * col[1][i]) / 3);
            }
            const uint32_t idx = readU32(blk + 12);
            for (int p = 0; p < 16; ++p) {
                const int ci = static_cast<int>((idx >> (2 * p)) & 3);
                const int ai = static_cast<int>((abits >> (3 * p)) & 7);
                const size_t x = bx * 4 + p % 4, y = by * 4 + p / 4;
                uint8_t* o = &rgba[(y * w + x) * 4];
                o[0] = col[ci][0];
                o[1] = col[ci][1];
                o[2] = col[ci][2];
                o[3] = alpha[ai];
            }
        }
    }
    return true;
}

}  // namespace tpk

#endif  // NFSMW_TPK_DIR_H
