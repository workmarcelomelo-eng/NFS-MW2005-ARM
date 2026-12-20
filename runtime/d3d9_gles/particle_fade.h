#pragma once
// NFSMW_SMOKE_LIGHT=1 (also in the in-game menu): particles dissolve as they get close to the camera. With the camera
// inside the tyre smoke every puff covers the whole screen, and a frame costs 10 to 20 ms more (docs/PERFORMANCE.md, 17).
#include <string>

// Distances in metres: nothing is drawn nearer than the first, all of it beyond the second.
constexpr float kParticleFadeNear = 3.0f, kParticleFadeFar = 6.0f;

// Adds the fade to the vertex shader of IDI_PARTICLES_FX (u_near = the two distances; 0,0 turns it off). Any other
// shader is left alone (false).
inline bool fadeParticlesNearCamera(std::string& glsl) {
    if (glsl.find("u_near") != std::string::npos) return false;
    for (const char* line : {"vs_oT1.w = dot(vs_v0, vs_c7);", "vs_oD0 = vs_v1;", "vs_oT0.xy = vs_v2.xy;"})
        if (glsl.find(line) == std::string::npos) return false;
    const size_t main = glsl.find("void main()"), end = glsl.rfind('}');
    if (main == std::string::npos || end == std::string::npos || end < main) return false;
    glsl.insert(end, "\tif (u_near.y > 0.0) {\n"
                     "\t\tfloat near_fade = clamp((gl_Position.w - u_near.x) / (u_near.y - u_near.x), 0.0, 1.0);\n"
                     "\t\tvs_oD0.w *= near_fade;\n"
                     "\t\tif (near_fade <= 0.0) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);\n"
                     "\t}\n");
    glsl.insert(main, "uniform highp vec2 u_near;\n");
    return true;
}
