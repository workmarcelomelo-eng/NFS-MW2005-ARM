#pragma once
// Light on the side of a car turned away from the sun ("Luz nas áreas escuras", picture_look.h darkLight). The vertex shaders of
// IDI_CAR_FX give a face max(0, min(1, normal . light + 0.1)) of each of three lights, and there is no other light: a face turned
// away from all of them gets a tenth, and dark paint in shade or bad weather goes black. Here a share u_carLight of every
// light, in the colour it has at that place, reaches every face; the lit side keeps what it had.
#include <string>

// Any other shader is left alone (false).
inline bool lightCarShade(std::string& glsl) {
    const std::string game = " = vec4(0.01, 0.0, 1.0, 0.100000001);";
    const size_t at = glsl.find(game), start = at == std::string::npos ? at : glsl.rfind("const vec4 vs_c", at);
    const size_t main = glsl.find("void main()");
    if (start == std::string::npos || main == std::string::npos || glsl.find("u_carLight") != std::string::npos) return false;
    const std::string tenth = " + " + glsl.substr(start + 11, at - start - 11) + ".w;";
    int lights = 0;
    for (size_t p = glsl.find(tenth); p != std::string::npos; p = glsl.find(tenth, p + 1)) ++lights;
    if (lights != 3) return false;
    const std::string shared = " * (1.0 - u_carLight)" + tenth.substr(0, tenth.size() - 1) + " + u_carLight;";
    for (size_t p = glsl.find(tenth); p != std::string::npos; p = glsl.find(tenth, p + shared.size())) glsl.replace(p, tenth.size(), shared);
    glsl.insert(main, "uniform highp float u_carLight;\n");
    return true;
}
