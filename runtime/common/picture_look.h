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
    float tint[3], on;                             // factors of the light's colour (c5); on = 0: the game's picture
    float bloom, desaturation, warm, red;          // factors of c2 and c6; how much yellow the scene loses, and of it red
    float gain[3], knee;                           // colour balance and brightness; where highlights start to bend (1 = never)
    float shadow[3], white;                        // added to the dark parts; the brightness that comes out as 1
    float saturation, contrast, split, even;       // split: the game's picture left of this x (NFSMW_LOOK_SPLIT)
                                                   // even: draws red to green where yellow left, or asphalt turns pink
};
static_assert(sizeof(Values) == kVectors * 16, "u_look");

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
    v.on = palette <= 0 && !lights && !temperature && !saturation && !contrast && !brightness ? 0.0f : 1.0f;
    v.bloom = lights == 0 ? 1.0f : lights == 1 ? 0.85f : 0.65f;
    v.desaturation = l.desaturation; v.warm = l.warm; v.red = l.red;
    v.gain[0] = level * (1.0f + heat); v.gain[1] = level; v.gain[2] = level * (1.0f - heat);
    v.knee = lights == 0 ? 1.0f : lights == 1 ? 0.60f : 0.50f;
    v.white = lights == 2 ? 2.2f : 1.9f;
    for (int i = 0; i < 3; ++i) v.shadow[i] = l.shadow[i];
    v.saturation = l.saturation + 0.12f * step(saturation);
    v.contrast = l.contrast + 0.14f * step(contrast);
    v.even = l.even;
    return v;
}

// Rewrites the shader of that pass; any other one is left alone (false).
inline bool add(std::string& glsl) {
    const std::string c2 = "#define ps_c2 ps_uniforms_vec4[2]", c5 = "#define ps_c5 ps_uniforms_vec4[5]", c6 = "#define ps_c6 ps_uniforms_vec4[6]";
    const std::string scene = "\tps_r1 = texture2D(ps_s0, ps_t0.xy);\n", out = "\tps_oC0 = ps_r0;", main = "void main()\n{\n";
    for (const std::string& s : {c2, c5, c6, scene, out, main, std::string("ps_r3.xyz = (ps_c6.xxx * ps_r1.xyz) + ps_r0.www;"),
                                 std::string("ps_r0.w = ps_r2.y * ps_c2.x;"), std::string("ps_r4.xyz = ps_r0.www * ps_c5.xyz;")}) {
        const size_t at = glsl.find(s);
        if (at == std::string::npos || glsl.find(s, at + 1) != std::string::npos) return false;
    }
    const auto swap = [&](const std::string& from, const std::string& to) { glsl.replace(glsl.find(from), from.size(), to); };
    swap(c2, "#define ps_c2 look_c2"); swap(c5, "#define ps_c5 look_c5"); swap(c6, "#define ps_c6 look_c6");
    swap(out, "\tif (look_on) ps_r0.xyz = look_finish(ps_r0.xyz);\n" + out);
    swap(scene, scene + "\tif (look_on) ps_r1.xyz = look_scene(ps_r1.xyz);\n");
    swap(main,
         "uniform vec4 u_look[5];\n"
         "vec4 look_c2, look_c5, look_c6;\n"
         "bool look_on;\n"
         // Takes yellow out of greyish things (asphalt, concrete, sky); a yellow car is far from grey and keeps most of it.
         "vec3 look_scene(vec3 c) {\n"
         "\tfloat top = max(max(c.r, c.g), 0.004);\n"
         "\tfloat yellow = max(min(c.r, c.g) - c.b, 0.0);\n"
         "\tyellow *= (1.0 - yellow / top) * u_look[1].z;\n"
         "\tfloat red = max(c.r - c.g, 0.0) * min(yellow / top * u_look[4].w, 1.0);\n"
         "\treturn vec3(c.r - yellow * u_look[1].w - red, c.g, c.b + yellow);\n"
         "}\n"
         // Highlights bend towards white level instead of being cut, all three colours together so that they keep their hue.
         "vec3 look_finish(vec3 c) {\n"
         "\tc = max(c, 0.0) * u_look[2].rgb;\n"
         "\tfloat top = max(max(c.r, c.g), c.b), knee = u_look[2].w;\n"
         "\tif (top > knee && knee < 0.99) {\n"
         "\t\tfloat room = 1.0 - knee, over = (top - knee) / room, most = (u_look[3].w - knee) / room;\n"
         "\t\tc *= (knee + room * over * (1.0 + over / (most * most)) / (1.0 + over)) / top;\n"
         "\t}\n"
         "\tfloat light = dot(c, vec3(0.2126, 0.7152, 0.0722)), dark = clamp(1.0 - light, 0.0, 1.0);\n"
         "\tc = clamp(mix(vec3(light), c, u_look[4].x) + u_look[3].rgb * dark * dark, 0.0, 1.0);\n"
         "\treturn c + (c * c * (3.0 - 2.0 * c) - c) * u_look[4].y;\n"
         "}\n" + main +
         "\tlook_c2 = ps_uniforms_vec4[2]; look_c5 = ps_uniforms_vec4[5]; look_c6 = ps_uniforms_vec4[6];\n"
         "\tlook_on = u_look[0].w > 0.0 && ps_t0.x >= u_look[4].z;\n"
         "\tif (look_on) {\n"
         "\t\tlook_c2.x *= u_look[1].x;\n"
         "\t\tlook_c5.rgb *= u_look[0].rgb;\n"
         "\t\tlook_c6.x += look_c6.y * (1.0 - u_look[1].y);\n"
         "\t\tlook_c6.y *= u_look[1].y;\n"
         "\t}\n");
    return true;
}

}  // namespace picture_look
