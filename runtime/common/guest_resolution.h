/* Two sizes, both defined here and nowhere else:
 *   kGuestBackBuffer  the game's own 640x480 back buffer (4:3), used with NFSMW_ASPECT=4:3.
 *   kGuestResolution  the output: the logical 1280x720 landscape picture the host shows, and the default
 *                     render size. A 4:3 back buffer gets black bars, 160 px each side. The RG52 Mini panel is a
 *                     720x1280 portrait panel rotated for play (NFSMW_ROTATE); that is a later decision.
 * Usable from C and C++.
 */
#ifndef NFS_GUEST_RESOLUTION_H
#define NFS_GUEST_RESOLUTION_H

#define GUEST_RENDER_WIDTH 1280
#define GUEST_RENDER_HEIGHT 720
#define GUEST_BACK_BUFFER_WIDTH 640
#define GUEST_BACK_BUFFER_HEIGHT 480

#ifdef __cplusplus
#include <cstdint>

struct GuestResolution {
    uint32_t width;
    uint32_t height;
};

inline constexpr GuestResolution kGuestResolution{GUEST_RENDER_WIDTH, GUEST_RENDER_HEIGHT};
inline constexpr GuestResolution kGuestBackBuffer{GUEST_BACK_BUFFER_WIDTH, GUEST_BACK_BUFFER_HEIGHT};
#endif

#endif /* NFS_GUEST_RESOLUTION_H */
