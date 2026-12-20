/* Guest back buffer size, chosen once by the host (main.cpp chooseResolution). The game is told the same
 * size (shims_mw.c mw_race_resolution); the present path scales it into the output (kGuestResolution), with
 * bars when the shape differs (fitAspectRect below).
 *
 *   default               kGuestResolution (1280x720, the panel)
 *   NFSMW_ASPECT=4:3      kGuestBackBuffer (640x480, the game's own 4:3 size; about a third of the GPU time)
 *   NFSMW_RENDER_SCALE    0.25..1 of the chosen size (scaled up on screen; saves GPU time)
 *   NFSMW_RENDER=WxH      explicit size, wins over every other setting
 *
 * Header-only and free of SDL, so tests/runtime can pin the default without a display.
 */
#ifndef NFS_RENDER_SIZE_H
#define NFS_RENDER_SIZE_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "guest_resolution.h"

// Parses "WxH" with the limits the runtime accepts for NFSMW_RENDER and NFSMW_SCREEN.
inline bool parseRenderSize(const char* text, uint32_t& w, uint32_t& h) {
    unsigned a = 0, b = 0;
    if (!text || std::sscanf(text, "%ux%u", &a, &b) != 2 || a < 320 || b < 240 || a > 8192 || b > 8192) return false;
    w = a;
    h = b;
    return true;
}

// aspect, scale and explicitSize are the raw environment values (nullptr when unset).
inline GuestResolution chooseRenderSize(const char* aspect, const char* scale, const char* explicitSize) {
    const bool force43 = aspect && (!std::strcmp(aspect, "4:3") || !std::strcmp(aspect, "43"));
    const GuestResolution base = force43 ? kGuestBackBuffer : kGuestResolution;
    uint32_t rw = base.width, rh = base.height;
    if (scale) {
        const double f = std::atof(scale);
        if (f >= 0.25 && f < 1.0) {
            rw = static_cast<uint32_t>(rw * f);
            rh = static_cast<uint32_t>(rh * f);
        }
    }
    parseRenderSize(explicitSize, rw, rh);
    rw = std::max<uint32_t>(320, rw & ~1u);
    rh = std::max<uint32_t>(240, rh & ~1u);
    return GuestResolution{rw, rh};
}

// Where a srcW x srcH picture lands inside an outW x outH output when it keeps its aspect ratio:
// centred, with bars on the sides (wider output) or top and bottom (taller output).
struct FitRect {
    uint32_t x, y, w, h;
};

inline FitRect fitAspectRect(uint32_t srcW, uint32_t srcH, uint32_t outW, uint32_t outH) {
    FitRect r{0, 0, outW, outH};
    if (!srcW || !srcH || !outW || !outH) return r;
    // Compare srcW/srcH with outW/outH without division: the picture is wider when srcW*outH > outW*srcH.
    if (static_cast<uint64_t>(srcW) * outH > static_cast<uint64_t>(outW) * srcH) {
        r.h = static_cast<uint32_t>(static_cast<uint64_t>(outW) * srcH / srcW);
    } else {
        r.w = static_cast<uint32_t>(static_cast<uint64_t>(outH) * srcW / srcH);
    }
    r.x = (outW - r.w) / 2;
    r.y = (outH - r.h) / 2;
    return r;
}

#endif /* NFS_RENDER_SIZE_H */
