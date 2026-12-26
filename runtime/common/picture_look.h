#pragma once
// Colours and light of the picture (the settings menu's "Cores e iluminação" page). All of it happens inside the game's
// own last pass over the 3D picture (the ps_2_0 shader of IDI_VISUALTREATMENT_FX), before the speedometer and the menus
// are drawn: no extra pass, and they keep their colours.
//
// That pass takes half of the colour away (c6), and adds the scene again 1.75 times (c2) in a yellow with half of the
// blue missing (c5 = 0.88 0.80 0.44) wherever it is bright: the game's hot look and its burnt lights. The palettes
// change those numbers by a factor, so whatever the game itself does with them still shows.
#include <algorithm>
#include <string>

namespace picture_look {

constexpr int kVectors = 5;
// u_look, as the shader reads it.
struct Values {
    float tint[3], edges;                          // factors of the light's colour (c5); edge blur, 0 = none
    float bloom, desaturation, warm, red;          // factors of c2 and c6; how much yellow the scene loses, and of it red
    float gain[3], knee;                           // colour balance and brightness; where highlights start to bend (8 = never)
    float shadow[3], white;                        // added to the dark parts; how the bend ends: 1 / m^2, m = the brightness that comes
                                                   // out as 1, counted from the knee in units of what is left above it
    float saturation, contrast, split, even;       // split: the game's picture left of this x (NFSMW_LOOK_SPLIT)
                                                   // even: draws red to green where yellow left, or asphalt turns pink
};
static_assert(sizeof(Values) == kVectors * 16, "u_look");

// Light in the dark parts, a cheap stand-in for HDR. Always there: the player approved it and wanted no switch.
// That pass brightens or darkens each pixel by how bright its *surroundings* are (a blurred copy of the scene), so a dark car
// darkened the bright road around it: a pixel brighter than its surroundings now goes by its own light.
constexpr float kDarkLift = 1.6f;                  // light added to the dark parts, in proportion to what is there: black stays black
constexpr float kDarkEnd = 0.35f;                  // brightness from which nothing is added

// Blur towards the middle of the picture, only at its left and right, growing with the camera's speed: at 30 FPS that is where
// things jump the most from one frame to the next. The game's own motion blur draws the whole picture again (10% of the
// frames); this one reads the scene five times more, for the pixels near the edges, in a pass that is there anyway.
constexpr float kBlurFrom = 11.0f, kBlurFull = 45.0f;      // metres per second: 40 and 160 km/h
constexpr float kBlurReach[] = {0.0f, 0.075f, 0.130f};     // of the way to the middle, at the very edge: off, normal, strong
inline float edgeBlur(float metresPerSecond, int strength) {
    return kBlurReach[std::clamp(strength, 0, 2)] * std::clamp((metresPerSecond - kBlurFrom) / (kBlurFull - kBlurFrom), 0.0f, 1.0f);
}

enum Palette : int { kOriginal = 0, kModern = 1, kCold = 2, kVivid = 3 };

// palette and lights: choices of the menu (lights: 0 the game's, 1 soft, 2 softer). The others: steps from -2 to 2.
inline Values values(int palette, int lights, int temperature, int saturation, int contrast, int brightness) {
    struct Look { float light[3], desaturation, warm, red, shadow[3], saturation, contrast, even; };
    static const Look looks[] = {
        {{0.88f, 0.80f, 0.44f}, 1.0f, 0.0f, 0.0f, {0, 0, 0}, 1.0f, 0.0f, 0.0f},
        {{0.79f, 0.81f, 0.82f}, 0.4f, 1.0f, 0.16f, {0.004f, 0.004f, 0.006f}, 1.08f, 0.04f, 1.5f},
        {{0.72f, 0.80f, 0.93f}, 0.6f, 1.2f, 0.30f, {0, 0.006f, 0.022f}, 1.0f, 0.10f, 2.0f},
        {{0.84f, 0.81f, 0.72f}, 0.0f, 0.7f, 0.12f, {0, 0, 0}, 1.18f, 0.12f, 0.8f},
    };
    const Look& l = looks[std::clamp(palette, 0, 3)];
    lights = std::clamp(lights, 0, 2);
    const auto step = [](int s) { return static_cast<float>(std::clamp(s, -2, 2)); };
    const float level = 1.0f + 0.1f * step(brightness), heat = 0.05f * step(temperature);
    Values v{};
    v.tint[0] = l.light[0] / 0.88f; v.tint[1] = l.light[1] / 0.80f; v.tint[2] = l.light[2] / 0.44f;
    v.bloom = lights == 0 ? 1.0f : lights == 1 ? 0.85f : 0.65f;
    v.desaturation = l.desaturation; v.warm = l.warm; v.red = l.red;
    v.gain[0] = level * (1.0f + heat); v.gain[1] = level; v.gain[2] = level * (1.0f - heat);
    v.knee = lights == 0 ? 8.0f : lights == 1 ? 0.60f : 0.50f;
    const float most = lights == 0 ? 1.0f : ((lights == 2 ? 2.2f : 1.9f) - v.knee) / (1.0f - v.knee);
    v.white = 1.0f / (most * most);
    for (int i = 0; i < 3; ++i) v.shadow[i] = l.shadow[i];
    v.saturation = l.saturation + 0.12f * step(saturation);
    v.contrast = l.contrast + 0.14f * step(contrast);
    v.even = l.even;
    return v;
}

// Rewrites the shader of that pass; any other one is left alone (false). It runs for every pixel of the screen, so what is
// the same for all of them stays in expressions of uniforms alone, which the driver works out once per draw.
// split: also compile the comparison of NFSMW_LOOK_SPLIT.
inline bool add(std::string& glsl, bool split = false) {
    const std::string c2 = "#define ps_c2 ps_uniforms_vec4[2]", c3 = "#define ps_c3 ps_uniforms_vec4[3]",
                      c5 = "#define ps_c5 ps_uniforms_vec4[5]", c6 = "#define ps_c6 ps_uniforms_vec4[6]";
    const std::string scene = "\tps_r1 = texture2D(ps_s0, ps_t0.xy);\n", out = "\tps_oC0 = ps_r0;", main = "void main()\n{\n",
                      around = "\tps_r2 = texture2D(ps_s3, ps_r0.xy);\n";
    for (const std::string& s : {c2, c3, c5, c6, scene, out, main, around, std::string("ps_r3.xyz = (ps_c6.xxx * ps_r1.xyz) + ps_r0.www;"),
                                 std::string("ps_r0.w = ps_r2.y * ps_c2.x;"), std::string("ps_r4.xyz = ps_r0.www * ps_c5.xyz;"),
                                 std::string("ps_r1.xyz = ps_r1.xyz * ps_c3.xxx;")}) {
        const size_t at = glsl.find(s);
        if (at == std::string::npos || glsl.find(s, at + 1) != std::string::npos) return false;
    }
    const auto swap = [&](const std::string& from, const std::string& to) { glsl.replace(glsl.find(from), from.size(), to); };
    const std::string on = split ? "if (look_on) " : "";
    // With the game's colours chosen every factor here is exactly 1.
    swap(c2, "#define ps_c2 (ps_uniforms_vec4[2] * u_look[1].x)");
    swap(c5, "#define ps_c5 (ps_uniforms_vec4[5] * vec4(u_look[0].rgb, 1.0))");
    swap(c6, "#define ps_c6 vec4(ps_uniforms_vec4[6].x + ps_uniforms_vec4[6].y * (1.0 - u_look[1].y), ps_uniforms_vec4[6].y * u_look[1].y, 0.0, 0.0)");
    if (split) {
        glsl.replace(glsl.find("ps_c2 (ps_uniforms_vec4[2] * u_look[1].x)"), 41, "ps_c2 (ps_uniforms_vec4[2] * (look_on ? u_look[1].x : 1.0))");
        swap("vec4(u_look[0].rgb, 1.0)", "(look_on ? vec4(u_look[0].rgb, 1.0) : vec4(1.0))");
        swap("ps_uniforms_vec4[6].y * (1.0 - u_look[1].y)", "ps_uniforms_vec4[6].y * (look_on ? 1.0 - u_look[1].y : 0.0)");
        swap("ps_uniforms_vec4[6].y * u_look[1].y", "ps_uniforms_vec4[6].y * (look_on ? u_look[1].y : 1.0)");
    }
    swap(out, "\t" + on + "ps_r0.xyz = look_finish(look_dark(ps_r0.xyz));\n" + out);
    swap(around, "\t" + on + "ps_r0.x = max(ps_r0.x, dot(ps_r1.xyz, ps_c0.xyz));\n" + around);
    swap(scene, "\tps_r1 = look_edges(ps_s0, ps_t0.xy);\n\t" + on + "ps_r1.xyz = look_scene(ps_r1.xyz);\n");
    swap(main,
         "uniform vec4 u_look[5];\n"
         "vec4 look_edges(sampler2D s, highp vec2 at) {\n"
         "\tvec4 c = texture2D(s, at);\n"
         "\tfloat edge = clamp((abs(at.x - 0.5) - 0.15) * 2.9, 0.0, 1.0) * u_look[0].w;\n"
         "\tif (edge > 0.001) {\n"
         "\t\thighp vec2 way = (vec2(0.5) - at) * (edge * 0.2);\n"
         // Each pixel starts at another point of the step, or a lamp would show as six lamps in a row.
         "\t\thighp float start = fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
         "\t\tat += way * start;\n"
         "\t\tc = (texture2D(s, at) + texture2D(s, at + way) + texture2D(s, at + way * 2.0) + texture2D(s, at + way * 3.0)\n"
         "\t\t     + texture2D(s, at + way * 4.0)) * 0.2;\n"
         "\t}\n"
         "\treturn c;\n"
         "}\n"
         // Takes yellow out of greyish things (asphalt, concrete, sky); a yellow car is far from grey and keeps most of it.
         "vec3 look_scene(vec3 c) {\n"
         "\tfloat yellow = max(min(c.r, c.g) - c.b, 0.0);\n"
         "\tfloat share = yellow / max(max(c.r, c.g), 0.004);\n"
         "\tshare = (share - share * share) * u_look[1].z;\n"
         "\tyellow = share * max(c.r, c.g);\n"
         "\tc.r -= yellow * u_look[1].w + max(c.r - c.g, 0.0) * min(share * u_look[4].w, 1.0);\n"
         "\tc.b += yellow;\n"
         "\treturn c;\n"
         "}\n"
         "vec3 look_dark(vec3 c) {\n"
         "\tfloat dark = max(1.0 - max(max(c.r, c.g), c.b) * " + std::to_string(1.0f / kDarkEnd) + ", 0.0);\n"
         "\treturn c * (1.0 + " + std::to_string(kDarkLift) + " * dark * dark);\n"
         "}\n"
         // Highlights bend towards white level instead of being cut, all three colours together so that they keep their hue.
         "vec3 look_finish(vec3 c) {\n"
         "\tc *= u_look[2].rgb;\n"
         "\tfloat top = max(max(c.r, c.g), max(c.b, 0.004)), knee = u_look[2].w;\n"
         "\tfloat over = max(top - knee, 0.0) * (1.0 / (1.001 - knee));\n"
         "\tc *= (min(top, knee) * (1.0 + over) + (1.001 - knee) * over * (1.0 + over * u_look[3].w)) / (top + top * over);\n"
         "\tfloat light = dot(c, vec3(0.2126, 0.7152, 0.0722)), dark = 1.0 - min(light, 1.0);\n"
         "\tc = clamp(c * u_look[4].x + light * (1.0 - u_look[4].x) + u_look[3].rgb * (dark * dark), 0.0, 1.0);\n"
         "\treturn c + c * (c * (3.0 - 2.0 * c) - 1.0) * u_look[4].y;\n"
         "}\n" + main + (split ? "\tbool look_on = ps_t0.x >= u_look[4].z;\n" : ""));
    return true;
}

}  // namespace picture_look
