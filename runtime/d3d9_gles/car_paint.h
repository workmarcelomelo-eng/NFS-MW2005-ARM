#pragma once
// Car paint of Most Wanted (pixel shaders of IDI_CAR_FX). The game adds the reflection on top of the lit paint with no
// limit, so a bright sky over light or sunlit paint passes 1.0 and the car turns plain white. The ps_1_1 version, the
// one in use with g_ShadowDetail 0, also lacks the "reflection * 0.5" that all the ps_2_x versions have.
#include <string>

// Whether a pixel shader is one of them: they all end with that sum.
inline bool isCarPaint(const std::string& glsl) {
    return glsl.find("ps_r0.xyz = (ps_r1.xyz * ps_v0.www) + ps_r0.xyz;") != std::string::npos ||
           (glsl.find("ps_r0.xyz = (ps_r0.xyz * ps_r1.www) + ps_r1.xyz;") != std::string::npos && glsl.find("uniform samplerCube") != std::string::npos);
}

// Rewrites that last sum: half the reflection in every version, fading where the paint is already bright, so it can no
// longer push the colour to white. Dark paint keeps it. Returns false (source untouched) for any other shader.
inline bool softenCarReflection(std::string& glsl) {
    static const struct { std::string sum, soft; } versions[] = {
        // ps_2_x (the reflection in r1 is already halved). Some world shaders end with the same sum, without a cube map.
        {"ps_r0.xyz = (ps_r0.xyz * ps_r1.www) + ps_r1.xyz;",
         "ps_r0.xyz = ps_r0.xyz * ps_r1.www;\n"
         "\tps_r0.xyz = ps_r0.xyz + ps_r1.xyz * (1.0 - clamp(ps_r0.xyz, 0.0, 1.0));"},
        // ps_1_1
        {"ps_r0.xyz = (ps_r1.xyz * ps_v0.www) + ps_r0.xyz;",
         "ps_r0.xyz = ps_r0.xyz + ps_r1.xyz * ps_v0.www * 0.5 * (1.0 - clamp(ps_r0.xyz, 0.0, 1.0));"},
    };
    for (const auto& v : versions) {
        const size_t at = glsl.find(v.sum);
        if (at == std::string::npos) continue;
        if (&v == &versions[0] && glsl.find("uniform samplerCube") == std::string::npos) continue;
        glsl.replace(at, v.sum.size(), v.soft);
        return true;
    }
    return false;
}
