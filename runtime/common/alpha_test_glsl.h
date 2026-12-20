#pragma once
// Direct3D 9 alpha test as GLSL, one shader variant per comparison. A shader that can discard makes the Mali run every
// covered pixel (no hidden pixel removal, late depth), so opaque draws (test off) get a shader without it.
#include <string>

// Variant key: the D3DCMPFUNC (1 never .. 7 greater or equal), 0 when the test is off or always passes.
inline unsigned alphaTestKey(bool enabled, unsigned func) { return enabled && func >= 1 && func <= 7 ? func : 0; }

// Goes at the end of main(). u_alphaTest.y = reference; compared in 8-bit space like D3D9 (ALPHAREF is 0..255).
inline std::string alphaTestGLSL(unsigned key) {
    static const char* const fails[8] = {nullptr, "true", "at_a >= at_r", "at_a != at_r", "at_a > at_r", "at_a <= at_r", "at_a == at_r", "at_a < at_r"};
    if (key < 1 || key > 7) return "";
    return std::string("\t{\n"
        "\t\tfloat at_a = floor(clamp(gl_FragColor.a, 0.0, 1.0) * 255.0 + 0.5);\n"
        "\t\tfloat at_r = u_alphaTest.y;\n"
        "\t\tif (") + fails[key] + ") discard;\n\t}\n";
}
