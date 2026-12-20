// Host test for runtime/common/tpk_dir.h against the real XtendedInputButtons.tpk.
// Usage: test_tpk_dir <path to XtendedInputButtons.tpk>
#include "tpk_dir.h"

#include <cstdio>
#include <fstream>
#include <iterator>

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <XtendedInputButtons.tpk>\n", argv[0]);
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", argv[1]);
        return 2;
    }
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    std::vector<tpk::Entry> entries;
    CHECK(tpk::parse(file.data(), file.size(), 192, entries));
    CHECK(entries.size() == 192);
    if (!entries.empty()) {
        CHECK(entries.front().name == "XB360MW_LANALOG_UP");
        CHECK(entries.front().dataOffset == 0x7D80);
        CHECK(entries.front().width == 128 && entries.front().height == 128);
        CHECK(entries.front().mipChainSize == 21872);
        CHECK(entries.front().baseSize == 16384);
    }
    for (size_t i = 1; i < entries.size(); ++i) CHECK(entries[i - 1].key < entries[i].key);  // sorted by key

    const tpk::Entry* a = tpk::find(entries, "XB360_A");
    CHECK(a != nullptr);
    CHECK(tpk::find(entries, "XBONE_A") != nullptr);
    CHECK(tpk::find(entries, "PS4_CROSS") != nullptr);
    CHECK(tpk::find(entries, "NO_SUCH_BUTTON") == nullptr);

    if (a) {
        std::vector<uint8_t> rgba;
        CHECK(tpk::decodeDxt5(file.data() + a->dataOffset, a->baseSize, a->width, a->height, rgba));
        CHECK(rgba.size() == 128u * 128u * 4u);
        size_t opaque = 0;
        for (size_t p = 0; p < rgba.size(); p += 4)
            if (rgba[p + 3] > 128) ++opaque;
        // The glyph is a ring plus a letter: a few thousand opaque pixels, neither empty nor full.
        std::printf("XB360_A opaque pixels: %zu\n", opaque);
        CHECK(opaque > 2000 && opaque < 8000);
    }

    if (failures == 0) std::printf("PASS: tpk_dir (%zu entries)\n", entries.size());
    return failures ? 1 : 0;
}
