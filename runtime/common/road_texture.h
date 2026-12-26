#pragma once
// Which of the game's textures lie on the ground, by the name each has in the game's files. Seen almost edge on, the road
// ahead is what a slanted-texture (anisotropic) filter sharpens; walls, signs and trees keep the plain filter, which is cheaper.
#include <cstdint>
#include <cstring>

namespace road_texture {

// The game's description of a texture: a pointer to the part with the D3D texture, and the name.
constexpr uint32_t kNameAt = 0x0C, kNameLength = 24, kD3dTextureAt = 0x18;

inline bool onGround(const char* name) {
    char n[kNameLength + 1] = {};
    std::strncpy(n, name, kNameLength);
    bool ground = false;
    for (const char* family : {"TRNS_", "TRN_", "RO_", "RDP_", "TER_"}) ground = ground || !std::strncmp(n, family, std::strlen(family));
    if (!ground) return false;
    for (const char* other : {"CLIFF", "HILLS", "MOUNT", "WATER", "POND", "FENCE", "METAL", "NUMBERS"}) if (std::strstr(n, other)) return false;
    return true;
}

}  // namespace road_texture
