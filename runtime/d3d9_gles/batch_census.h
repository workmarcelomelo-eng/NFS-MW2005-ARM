// NFSMW_BATCH_CENSUS=1 (diagnostics only): how many indexed draws of a frame could have been one. Every 8th frame, each
// draw is described by what a batch must share; a line every 128 frames gives the averages. Render thread only.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace batch_census {
struct Draw {
    uint64_t program, textures, states, buffers, mesh, psConstants;
    const std::vector<float>* vs;
    bool blended;
    uint32_t primitives;
};
inline bool on() { static const bool v = std::getenv("NFSMW_BATCH_CENSUS") != nullptr; return v; }
inline uint64_t mix(uint64_t h, uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); return h * 0xFF51AFD7ED558CCDull; }

struct Census {
    // counts of one 128-frame window
    double frames = 0, draws = 0, opaque = 0, runs = 0, runsNoPs = 0, sorted = 0, sortedAnyBuffer = 0, sortedAnyTexture = 0, sameMesh = 0, prims = 0, small = 0;
    double pairs = 0, changed = 0, registers = 0, over12 = 0;
    // this frame
    bool sampling = false;
    uint32_t pass = 0;
    uint64_t target = 0, last = 0, lastNoPs = 0;
    std::unordered_set<uint64_t> gSorted, gAnyBuffer, gAnyTexture, gMesh;
    std::unordered_map<uint64_t, std::vector<float>> previous;

    void add(const Draw& d, uint64_t rt) {
        if (!sampling) return;
        if (rt != target) { target = rt; ++pass; last = lastNoPs = 0; }
        ++draws; prims += d.primitives; if (d.primitives < 64) ++small;
        if (!d.blended) ++opaque;
        const uint64_t base = mix(mix(d.program, d.states), pass);
        const uint64_t noPs = mix(mix(base, d.textures), d.buffers), full = mix(noPs, d.psConstants);
        if (full != last) ++runs;          // the game's own order: draws in a row that share everything but place
        if (noPs != lastNoPs) ++runsNoPs;
        last = full; lastNoPs = noPs;
        // opaque draws may change places within a pass; blended ones may not, so each change starts a group
        const uint64_t order = d.blended ? mix(0x51, static_cast<uint64_t>(runs)) : 0;
        gSorted.insert(mix(full, order));
        gAnyBuffer.insert(mix(mix(mix(base, d.textures), d.psConstants), order));
        gAnyTexture.insert(mix(mix(base, d.psConstants), order));
        gMesh.insert(mix(mix(full, d.mesh), order));
        auto& p = previous[full];
        if (d.vs && !p.empty() && p.size() == d.vs->size()) {
            uint32_t n = 0;
            for (size_t i = 0; i + 3 < p.size(); i += 4) n += std::memcmp(&p[i], &(*d.vs)[i], 16) != 0;
            ++pairs; changed += n; registers += p.size() / 4; if (n > 12) ++over12;
        }
        if (d.vs) p = *d.vs;
    }
    void frameEnd(uint32_t frame) {
        if (sampling) {
            ++frames; sorted += gSorted.size(); sortedAnyBuffer += gAnyBuffer.size(); sortedAnyTexture += gAnyTexture.size(); sameMesh += gMesh.size();
            gSorted.clear(); gAnyBuffer.clear(); gAnyTexture.clear(); gMesh.clear(); previous.clear();
        }
        pass = 0; target = last = lastNoPs = 0;
        sampling = frame % 8 == 0;
        if (frame % 128 || !frames) return;
        const double f = frames, q = pairs ? pairs : 1;
        std::printf("[NFSMW BATCH] frame=%u indexed draws %.0f (%.0f opaque, %.0f under 64 triangles, %.0f triangles); batches: in the game's order %.0f "
                    "(%.0f if pixel constants went along), sorted %.0f, + shared buffers %.0f, + shared textures %.0f; only equal meshes %.0f; "
                    "between two of a batch %.1f of %.1f vertex registers change, over 12 in %.0f%%\n",
                    frame, draws / f, opaque / f, small / f, prims / f, runs / f, runsNoPs / f, sorted / f, sortedAnyBuffer / f, sortedAnyTexture / f, sameMesh / f,
                    changed / q, registers / q, 100 * over12 / q);
        frames = draws = opaque = runs = runsNoPs = sorted = sortedAnyBuffer = sortedAnyTexture = sameMesh = prims = small = pairs = changed = registers = over12 = 0;
    }
};
inline Census& census() { static Census c; return c; }
}  // namespace batch_census
