// IDI_FE_FX (the menu effect) read from the user's speed.exe and parsed by the vendored MojoShader effect parser.
// Needs NFSMW_SPEED_EXE=<path to speed.exe>; without it the test prints SKIP and passes (the game is not in the repo).
#include "../../runtime/d3d9_gles/car_paint.h"
#include "../../runtime/d3d9_gles/particle_fade.h"
#include "mini_test.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "mojoshader.h"
#include "d3dx_effect_desc.h"
#include "picture_look.h"
#include "../../runtime/d3d9_gles/car_light.h"

namespace {

std::vector<uint8_t> readFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

uint32_t rd16(const std::vector<uint8_t>& b, size_t at) { return b[at] | (b[at + 1] << 8); }
uint32_t rd32(const std::vector<uint8_t>& b, size_t at) {
    return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (uint32_t(b[at + 3]) << 24);
}

// File offset of an RVA, from the section table. Returns 0 and false when it is outside every section.
bool rvaToOffset(const std::vector<uint8_t>& image, uint32_t rva, size_t& offset) {
    size_t pe = rd32(image, 0x3c);
    size_t count = rd16(image, pe + 4 + 2);        // NumberOfSections
    size_t optionalSize = rd16(image, pe + 4 + 16);
    size_t table = pe + 4 + 20 + optionalSize;     // section table follows the optional header
    for (size_t i = 0; i < count; ++i) {
        size_t s = table + i * 40;
        uint32_t virtualSize = rd32(image, s + 8), va = rd32(image, s + 12);
        uint32_t raw = rd32(image, s + 20);
        uint32_t span = virtualSize ? virtualSize : rd32(image, s + 16);
        if (rva >= va && rva < va + span) {
            offset = raw + (rva - va);
            return true;
        }
    }
    return false;
}

// Resource directory walk: type RCDATA (10), then the name (IDI_FE_FX), then the first language entry.
bool findResource(const std::vector<uint8_t>& image, uint32_t wantType, const std::string& wantName,
                  std::vector<uint8_t>& out) {
    size_t pe = rd32(image, 0x3c);
    size_t optional = pe + 4 + 20;
    if (rd16(image, optional) != 0x10b) return false;  // PE32 only: speed.exe is PE32
    uint32_t dirRva = rd32(image, optional + 96 + 2 * 8);
    uint32_t dirSize = rd32(image, optional + 96 + 2 * 8 + 4);
    if (!dirRva || !dirSize) return false;
    size_t base = 0;
    if (!rvaToOffset(image, dirRva, base)) return false;

    auto entriesOf = [&](size_t dir, std::vector<std::pair<uint32_t, uint32_t>>& list) {
        size_t named = rd16(image, dir + 12), ids = rd16(image, dir + 14);
        for (size_t i = 0; i < named + ids; ++i) {
            size_t e = dir + 16 + i * 8;
            list.emplace_back(rd32(image, e), rd32(image, e + 4));
        }
    };
    auto nameIs = [&](uint32_t nameField, const std::string& want) {
        if (!(nameField & 0x80000000u)) return false;
        size_t s = base + (nameField & 0x7fffffffu);
        uint32_t len = rd16(image, s);
        if (len != want.size()) return false;
        for (uint32_t i = 0; i < len; ++i)
            if (rd16(image, s + 2 + 2 * i) != static_cast<uint8_t>(want[i])) return false;
        return true;
    };

    std::vector<std::pair<uint32_t, uint32_t>> types, names, langs;
    entriesOf(base, types);
    for (auto& [typeField, typeOff] : types) {
        if (typeField != wantType || !(typeOff & 0x80000000u)) continue;
        entriesOf(base + (typeOff & 0x7fffffffu), names);
        break;
    }
    for (auto& [nameField, nameOff] : names) {
        if (!nameIs(nameField, wantName) || !(nameOff & 0x80000000u)) continue;
        entriesOf(base + (nameOff & 0x7fffffffu), langs);
        if (langs.empty()) return false;
        size_t data = base + (langs.front().second & 0x7fffffffu);
        uint32_t rva = rd32(image, data), size = rd32(image, data + 4);
        size_t off = 0;
        if (!rvaToOffset(image, rva, off) || off + size > image.size()) return false;
        out.assign(image.begin() + off, image.begin() + off + size);
        return true;
    }
    return false;
}

// Backend for the parser test: each shader is parsed by MojoShader, nothing is bound to a device.
struct ParsedShader {
    const MOJOSHADER_parseData* parse;
};

// Every shader the effect hands to the backend, with its GLSLES translation result.
struct TranslatedShader {
    uint32_t version;
    int errors;
    std::string glsl;
};
std::vector<TranslatedShader> g_translated;

void* stubCompileShader(const void*, const char* mainfn, const unsigned char* tokens, const unsigned int size,
                        const MOJOSHADER_swizzle*, const unsigned int, const MOJOSHADER_samplerMap*,
                        const unsigned int) {
    (void)mainfn;
    // Same profile as the D3D9 GLES path (d3d9_gles_shaders.h): the version token is read from the bytecode itself.
    auto* shader = new ParsedShader{MOJOSHADER_parse(MOJOSHADER_PROFILE_GLSLES, nullptr, tokens, size, nullptr, 0,
                                                     nullptr, 0, nullptr, nullptr, nullptr)};
    if (size >= 4) {
        const uint32_t version = tokens[0] | (tokens[1] << 8) | (tokens[2] << 16) | (uint32_t(tokens[3]) << 24);
        g_translated.push_back({version, shader->parse->error_count, shader->parse->output ? shader->parse->output : ""});
    }
    return shader;
}
void stubShaderAddRef(void*) {}
void stubDeleteShader(const void*, void* shader) { delete static_cast<ParsedShader*>(shader); }
MOJOSHADER_parseData* stubGetParseData(void* shader) {
    return const_cast<MOJOSHADER_parseData*>(static_cast<ParsedShader*>(shader)->parse);
}
void stubBindShaders(const void*, void*, void*) {}
void stubGetBoundShaders(const void*, void** v, void** p) { *v = nullptr; *p = nullptr; }
void stubMapUniform(const void*, float**, int**, unsigned char**, float**, int**, unsigned char**) {}
void stubUnmapUniform(const void*) {}
const char* stubGetError(const void*) { return "compile failed"; }

const char* speedExePath() {
    const char* path = std::getenv("NFSMW_SPEED_EXE");
    return path && *path ? path : nullptr;
}

}  // namespace

MINI_TEST(FxResource, MenuEffectHeaderIsD3DX9Effect) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    ASSERT_TRUE(image.size() > 0x40);
    std::vector<uint8_t> fx;
    ASSERT_TRUE(findResource(image, 10, "IDI_FE_FX", fx));
    ASSERT_TRUE(fx.size() >= 8);
    EXPECT_EQ(rd32(fx, 0), 0xFEFF0901u);
}

MINI_TEST(FxResource, MojoShaderParsesMenuEffect) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    ASSERT_TRUE(findResource(image, 10, "IDI_FE_FX", fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    EXPECT_EQ(effect->error_count, 0);
    EXPECT_TRUE(effect->technique_count > 0);
    if (effect->error_count) std::printf("effect error: %s\n", effect->errors[0].error);
    MOJOSHADER_deleteEffect(effect);
}

// Every shader of IDI_WORLD_FX (the first effect the guest creates, 34 parameters and 8 techniques) must translate
// to GLSL ES without MojoShader errors. The ps_2_1 pixel shader (version 0xffff0201) and the ps_1_1 texcoord shader
// (0xffff0101) both failed here before the translator fixes.
MINI_TEST(FxResource, OnlyCarPaintReflectionIsSoftened) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    int softened = 0;
    for (const char* name : {"IDI_CAR_FX", "IDI_WORLD_FX", "IDI_WORLDREFLECT_FX", "IDI_GLOSSYWINDOW_FX", "IDI_WORLDBONE_FX",
                             "IDI_WORLDNORMALMAP_FX", "IDI_TREE_FX", "IDI_SKYBOX_FX", "IDI_PARTICLES_FX", "IDI_FE_FX"}) {
    ASSERT_TRUE(findResource(image, 10, name, fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    g_translated.clear();
    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    EXPECT_EQ(effect->error_count, 0);
    MOJOSHADER_deleteEffect(effect);

    for (const TranslatedShader& s : g_translated) {
        std::string glsl = s.glsl;
        EXPECT_EQ(isCarPaint(s.glsl), softenCarReflection(glsl));   // the same shaders wear the redrawn vinyls
        glsl = s.glsl;
        if (!softenCarReflection(glsl)) { EXPECT_TRUE(glsl == s.glsl); continue; }
        EXPECT_TRUE(std::string(name) == "IDI_CAR_FX");
        EXPECT_FALSE(softenCarReflection(glsl));
        ++softened;
    }
    }
    EXPECT_EQ(softened, 6);  // five ps_2_x and the ps_1_1
}

MINI_TEST(FxResource, OnlyParticlesFadeNearTheCamera) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    int faded = 0;
    for (const char* name : {"IDI_CAR_FX", "IDI_WORLD_FX", "IDI_WORLDREFLECT_FX", "IDI_GLOSSYWINDOW_FX", "IDI_WORLDBONE_FX",
                             "IDI_WORLDNORMALMAP_FX", "IDI_TREE_FX", "IDI_SKYBOX_FX", "IDI_PARTICLES_FX", "IDI_FE_FX"}) {
    ASSERT_TRUE(findResource(image, 10, name, fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    g_translated.clear();
    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    EXPECT_EQ(effect->error_count, 0);
    MOJOSHADER_deleteEffect(effect);

    for (const TranslatedShader& s : g_translated) {
        std::string glsl = s.glsl;
        if (!fadeParticlesNearCamera(glsl)) { EXPECT_TRUE(glsl == s.glsl); continue; }
        EXPECT_TRUE(std::string(name) == "IDI_PARTICLES_FX");
        EXPECT_FALSE(fadeParticlesNearCamera(glsl));
        ++faded;
    }
    }
    EXPECT_TRUE(faded > 0);
}

MINI_TEST(FxResource, EffectShadersTranslateToGLSLES) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    ASSERT_TRUE(findResource(image, 10, "IDI_WORLD_FX", fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    g_translated.clear();
    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    EXPECT_EQ(effect->error_count, 0);
    MOJOSHADER_deleteEffect(effect);

    bool sawPs21 = false, sawPs11 = false;
    for (const TranslatedShader& s : g_translated) {
        EXPECT_EQ(s.errors, 0);
        if (s.version == 0xffff0201u) {
            sawPs21 = true;
            EXPECT_TRUE(s.glsl.find("void main()") != std::string::npos);
        }
        if (s.version == 0xffff0101u) sawPs11 = true;
    }
    if (!sawPs21 || !sawPs11) {
        for (const TranslatedShader& s : g_translated)
            std::printf("  shader version %08x, %zu glsl bytes, %d errors\n", s.version, s.glsl.size(), s.errors);
    }
    EXPECT_TRUE(sawPs21);
    EXPECT_TRUE(sawPs11);
}

// GetParameterDesc of parameter 0 of IDI_WORLD_FX (the guest's first GetParameterDesc call, log method 4): the name,
// the type and the element count come from the parsed effect, through the same fill the guest method uses.
MINI_TEST(FxResource, WorldEffectParameterDesc) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    ASSERT_TRUE(findResource(image, 10, "IDI_WORLD_FX", fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    g_translated.clear();
    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    ASSERT_TRUE(effect->param_count > 0);

    // Guest strings are host copies here: the callback returns the 1-based index of the string.
    std::vector<std::string> strings;
    d3dx_effect_desc::GuestString guest = [&](const char* text) {
        strings.push_back(text);
        return static_cast<uint32_t>(strings.size());
    };
    uint32_t desc[d3dx_effect_desc::kParameterDwords] = {};
    d3dx_effect_desc::fillParameter(effect->params[0], guest, desc);
    ASSERT_TRUE(desc[0] >= 1 && desc[0] <= strings.size());
    // D3DXPC_VECTOR (1), D3DXPT_FLOAT (3): a float4 colour, not an array, 16 bytes.
    EXPECT_EQ(strings[desc[0] - 1], std::string("DiffuseColour"));
    EXPECT_EQ(strings[desc[1] - 1], std::string("DIFFUSECOLOUR"));
    EXPECT_EQ(desc[2], 1u);
    EXPECT_EQ(desc[3], 3u);
    EXPECT_EQ(desc[4], 1u);
    EXPECT_EQ(desc[5], 4u);
    EXPECT_EQ(desc[6], 0u);
    EXPECT_EQ(desc[10], 16u);
    MOJOSHADER_deleteEffect(effect);
}

// The registers uploaded for a draw must reach the last one the shader reads, arrays included, and no unknown case may
// shorten them.
MINI_TEST(FxResource, FloatRegistersReadCoversTheShader) {
    MOJOSHADER_uniform u[4] = {};
    u[0].type = MOJOSHADER_UNIFORM_FLOAT; u[0].index = 3;
    u[1].type = MOJOSHADER_UNIFORM_FLOAT; u[1].index = 10; u[1].array_count = 30;
    u[2].type = MOJOSHADER_UNIFORM_INT; u[2].index = 90;
    u[3].type = MOJOSHADER_UNIFORM_FLOAT; u[3].index = 80; u[3].constant = 1;   // in the shader's own text
    MOJOSHADER_parseData parse{};
    EXPECT_EQ(d3dx_effect_desc::floatRegistersRead(&parse, 256), 0u);
    parse.uniforms = u; parse.uniform_count = 4;
    EXPECT_EQ(d3dx_effect_desc::floatRegistersRead(&parse, 256), 40u);
    EXPECT_EQ(d3dx_effect_desc::floatRegistersRead(&parse, 32), 32u);
    parse.error_count = 1;
    EXPECT_EQ(d3dx_effect_desc::floatRegistersRead(&parse, 256), 256u);
    EXPECT_EQ(d3dx_effect_desc::floatRegistersRead(nullptr, 256), 256u);
}

// IDI_SCREENFILTER_FX is the first effect after IDI_WORLD_FX with a ps_1_1 pixel shader that failed in the GLES
// translator: a MOV into texture register t2 (register type 3, the same number as the vertex a0) was emitted as
// "ps_t2.w = int(ps_t1.w)", which does not compile. A pixel shader MOV must stay a float assignment.
MINI_TEST(FxResource, ScreenFilterShadersTranslateToGLSLES) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fx;
    ASSERT_TRUE(findResource(image, 10, "IDI_SCREENFILTER_FX", fx));

    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;

    g_translated.clear();
    const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()),
                                                               nullptr, 0, nullptr, 0, &ctx);
    ASSERT_TRUE(effect != nullptr);
    EXPECT_EQ(effect->error_count, 0);
    MOJOSHADER_deleteEffect(effect);

    EXPECT_TRUE(!g_translated.empty());
    for (const TranslatedShader& s : g_translated) {
        EXPECT_EQ(s.errors, 0);
        EXPECT_TRUE(s.glsl.find("int(ps_") == std::string::npos);
    }
}

// The menu's colours are put into one shader of the game, the ps_2_0 one of the last pass over the picture. A text that no
// longer matches would switch them off without a word; one that matches elsewhere would change another effect.
MINI_TEST(FxResource, PictureLookEntersOnlyTheVisualTreatment) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;
    for (const char* name : {"IDI_VISUALTREATMENT_FX", "IDI_SCREENFILTER_FX", "IDI_FILTER_FX", "IDI_OVERBRIGHT_FX", "IDI_CAR_FX",
                             "IDI_WORLD_FX", "IDI_WORLDREFLECT_FX", "IDI_FE_FX", "IDI_PARTICLES_FX", "IDI_SKYBOX_FX"}) {
        std::vector<uint8_t> fx;
        ASSERT_TRUE(findResource(image, 10, name, fx));
        g_translated.clear();
        const MOJOSHADER_effect* effect = MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()), nullptr, 0, nullptr, 0, &ctx);
        ASSERT_TRUE(effect != nullptr);
        MOJOSHADER_deleteEffect(effect);
        int cars = 0;
        for (const TranslatedShader& t : g_translated) {      // the light on the dark side of a car: every version of it, nothing else
            std::string glsl = t.glsl;
            if (lightCarShade(glsl)) {
                ++cars;
                int faces = 0;
                for (size_t p = glsl.find(" + 0.300000;"); p != std::string::npos; p = glsl.find(" + 0.300000;", p + 1)) ++faces;
                EXPECT_EQ(faces, 3);                          // one for each light
                EXPECT_FALSE(lightCarShade(glsl));
            } else {
                EXPECT_TRUE(glsl == t.glsl);
            }
        }
        EXPECT_EQ(cars, std::strcmp(name, "IDI_CAR_FX") ? 0 : 6);
        int changed = 0;
        for (const TranslatedShader& t : g_translated) {
            std::string glsl = t.glsl;
            if (picture_look::add(glsl)) {
                ++changed;
                EXPECT_EQ(t.version, 0xffff0200u);
                EXPECT_TRUE(glsl.find("uniform vec4 u_look[5];") != std::string::npos);
                EXPECT_FALSE(picture_look::add(glsl));   // once is enough
            } else {
                EXPECT_TRUE(glsl == t.glsl);
            }
        }
        EXPECT_EQ(changed, std::strcmp(name, "IDI_VISUALTREATMENT_FX") ? 0 : 1);
    }
    g_translated.clear();
}

// The sampler-to-texture link the guest's CommitChanges binds (d3dx_effect_desc::textureParamForSampler), resolved from
// the parsed effect. IDI_WORLD_FX: diffuse_sampler reads "diffusemap" and shadow_sampler reads "ShadowMap". The
// FilterTexture chain is in IDI_FILTER_FX (the second effect the guest uses for the 160x120 filter pass): filter_samplerN
// reads "FilterTextureN", although the sampler names never match a texture name.
namespace {

MOJOSHADER_samplerStateRegister samplerRegisterOf(const MOJOSHADER_effectParam& param) {
    MOJOSHADER_samplerStateRegister reg{};
    reg.sampler_name = param.value.name;
    reg.sampler_state_count = param.value.value_count;
    reg.sampler_states = param.value.valuesSS;
    return reg;
}

int paramIndexNamed(const MOJOSHADER_effect* effect, const char* name) {
    for (int i = 0; i < effect->param_count; ++i)
        if (effect->params[i].value.name && std::strcmp(effect->params[i].value.name, name) == 0) return i;
    return -1;
}

const char* linkedTextureName(const MOJOSHADER_effect* effect, const char* samplerName) {
    int sampler = paramIndexNamed(effect, samplerName);
    if (sampler < 0) return "(no sampler)";
    int texture = d3dx_effect_desc::textureParamForSampler(effect, samplerRegisterOf(effect->params[sampler]));
    if (texture < 0) return "(unresolved)";
    return effect->params[texture].value.name;
}

// True when the sampler's linked texture has the expected name; prints the actual name otherwise.
bool linkIs(const MOJOSHADER_effect* effect, const char* samplerName, const char* expected) {
    const char* got = linkedTextureName(effect, samplerName);
    if (std::strcmp(got, expected) == 0) return true;
    std::printf("  %s reads %s, expected %s\n", samplerName, got, expected);
    return false;
}

const MOJOSHADER_effect* compileNamed(const std::vector<uint8_t>& fx, MOJOSHADER_effectShaderContext& ctx) {
    ctx = MOJOSHADER_effectShaderContext{};
    ctx.compileShader = stubCompileShader;
    ctx.shaderAddRef = stubShaderAddRef;
    ctx.deleteShader = stubDeleteShader;
    ctx.getParseData = stubGetParseData;
    ctx.bindShaders = stubBindShaders;
    ctx.getBoundShaders = stubGetBoundShaders;
    ctx.mapUniformBufferMemory = stubMapUniform;
    ctx.unmapUniformBufferMemory = stubUnmapUniform;
    ctx.getError = stubGetError;
    return MOJOSHADER_compileEffect(fx.data(), static_cast<unsigned>(fx.size()), nullptr, 0, nullptr, 0, &ctx);
}

}  // namespace

MINI_TEST(FxResource, SamplersResolveToTheirTextures) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);

    std::vector<uint8_t> world;
    ASSERT_TRUE(findResource(image, 10, "IDI_WORLD_FX", world));
    MOJOSHADER_effectShaderContext worldCtx{};
    const MOJOSHADER_effect* worldFx = compileNamed(world, worldCtx);
    ASSERT_TRUE(worldFx != nullptr);
    EXPECT_TRUE(linkIs(worldFx, "diffuse_sampler", "diffusemap"));
    EXPECT_TRUE(linkIs(worldFx, "shadow_sampler", "ShadowMap"));
    MOJOSHADER_deleteEffect(worldFx);

    std::vector<uint8_t> filter;
    ASSERT_TRUE(findResource(image, 10, "IDI_FILTER_FX", filter));
    MOJOSHADER_effectShaderContext filterCtx{};
    const MOJOSHADER_effect* filterFx = compileNamed(filter, filterCtx);
    ASSERT_TRUE(filterFx != nullptr);
    EXPECT_TRUE(linkIs(filterFx, "filter_sampler0", "FilterTexture0"));
    EXPECT_TRUE(linkIs(filterFx, "filter_sampler1", "FilterTexture1"));
    EXPECT_TRUE(linkIs(filterFx, "filter_sampler2", "FilterTexture2"));
    EXPECT_TRUE(linkIs(filterFx, "filter_sampler3", "FilterTexture3"));
    MOJOSHADER_deleteEffect(filterFx);
}

namespace {
// The integer value of the technique annotation `name`, or -1 when the technique has no such annotation.
int techniqueAnnotation(const MOJOSHADER_effect* fx, int technique, const char* name) {
    const MOJOSHADER_effectTechnique& t = fx->techniques[technique];
    int index = d3dx_effect_desc::annotationByName(t.annotations, t.annotation_count, name);
    return index >= 0 ? t.annotations[index].valuesI[0] : -1;
}
}  // namespace

// MW picks each effect's technique from the "shader" and "shadowLevel" technique annotations (GetAnnotationByName,
// then GetInt). "shader" 0 or missing makes it treat the effect as fixed-function: it then calls SetTransform and
// never sets WorldViewProj, so the vertex shaders of the chosen technique get a zero matrix.
MINI_TEST(FxResource, TechniqueAnnotationsGiveTheShaderLevel) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);

    std::vector<uint8_t> fe;
    ASSERT_TRUE(findResource(image, 10, "IDI_FE_FX", fe));
    MOJOSHADER_effectShaderContext feCtx{};
    const MOJOSHADER_effect* feFx = compileNamed(fe, feCtx);
    ASSERT_TRUE(feFx != nullptr);
    ASSERT_TRUE(feFx->technique_count == 2);
    EXPECT_EQ(techniqueAnnotation(feFx, 0, "shader"), 1);   // "world": vertex and pixel shaders
    EXPECT_EQ(techniqueAnnotation(feFx, 1, "shader"), -1);  // "world_fixed": no annotation
    MOJOSHADER_deleteEffect(feFx);

    std::vector<uint8_t> world;
    ASSERT_TRUE(findResource(image, 10, "IDI_WORLD_FX", world));
    MOJOSHADER_effectShaderContext worldCtx{};
    const MOJOSHADER_effect* worldFx = compileNamed(world, worldCtx);
    ASSERT_TRUE(worldFx != nullptr);
    ASSERT_TRUE(worldFx->technique_count == 8);
    EXPECT_EQ(techniqueAnnotation(worldFx, 0, "shader"), 1);
    EXPECT_EQ(techniqueAnnotation(worldFx, 3, "shader"), 3);
    EXPECT_EQ(techniqueAnnotation(worldFx, 3, "shadowLevel"), 3);
    EXPECT_EQ(techniqueAnnotation(worldFx, 7, "shader"), 0);  // "world_fixed"
    EXPECT_EQ(techniqueAnnotation(worldFx, 0, "missing"), -1);
    MOJOSHADER_deleteEffect(worldFx);
}

namespace {
// The value MOJOSHADER_effectEvaluateExpression gives the state `type` of IDI_FE_FX "world" pass 0 (-1: none).
int evaluateFeState(const MOJOSHADER_effect* fx, int type) {
    const MOJOSHADER_effectPass& pass = fx->techniques[0].passes[0];
    for (unsigned s = 0; s < pass.state_count; ++s) {
        if (int(pass.states[s].type) != type) continue;
        for (int e = 0; e < fx->expression_count; ++e) {
            if (fx->expressions[e].state != &pass.states[s].value) continue;
            float result[4];
            if (!MOJOSHADER_effectEvaluateExpression(fx, &fx->expressions[e], result)) return -2;
            return int(result[0]);
        }
    }
    return -1;
}
void setInts(const MOJOSHADER_effect* fx, const char* name, const int* values, unsigned count) {
    for (int p = 0; p < fx->param_count; ++p)
        if (std::strcmp(fx->params[p].value.name, name) == 0)
            for (unsigned i = 0; i < count; ++i)  // one int per register (4 dwords) for int arrays and scalars
                MOJOSHADER_effectSetRawValueHandle(&fx->params[p], &values[i], i * 16u, 4);
}
}  // namespace

// Pass states written as parameters in the effect source ("ColorWriteEnable = FEColorWriteFlag;",
// "SrcBlend = BlendState[1];") are FX expressions in the binary. Unevaluated, their placeholder value (0) disabled
// colour writes and blending for every FE draw.
MINI_TEST(FxResource, PassStateExpressionsFollowTheirParameters) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fe;
    ASSERT_TRUE(findResource(image, 10, "IDI_FE_FX", fe));
    MOJOSHADER_effectShaderContext ctx{};
    const MOJOSHADER_effect* fx = compileNamed(fe, ctx);
    ASSERT_TRUE(fx != nullptr);
    EXPECT_TRUE(fx->expression_count > 0);

    // BlendState is {AlphaTestEnable, AlphaRef, AlphaBlendEnable, SrcBlend, DestBlend} in the FE pass.
    const int colorWrite = 0xF, cull = 1, blend[5] = {0, 0x80, 1, 5, 6};
    setInts(fx, "FEColorWriteFlag", &colorWrite, 1);
    setInts(fx, "Cull_Mode", &cull, 1);
    setInts(fx, "BlendState", blend, 5);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_COLORWRITEENABLE), 0xF);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_ALPHATESTENABLE), 0);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_ALPHAREF), 0x80);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_ALPHABLENDENABLE), 1);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_SRCBLEND), 5);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_DESTBLEND), 6);

    const int noWrite = 0;
    setInts(fx, "FEColorWriteFlag", &noWrite, 1);
    EXPECT_EQ(evaluateFeState(fx, MOJOSHADER_RS_COLORWRITEENABLE), 0);
    MOJOSHADER_deleteEffect(fx);
}

// The FE pass binds its texture with pass states ("Texture[0] = <diffusemap>" and the stage's filters): its ps_1_1
// shader has no constant table, so no sampler symbol names the texture. Unapplied, stage 0 kept whatever texture
// the previous effect left there (the 640x480 scene target).
MINI_TEST(FxResource, FePassBindsDiffusemapOnStageZero) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> fe;
    ASSERT_TRUE(findResource(image, 10, "IDI_FE_FX", fe));
    MOJOSHADER_effectShaderContext ctx{};
    const MOJOSHADER_effect* fx = compileNamed(fe, ctx);
    ASSERT_TRUE(fx != nullptr);
    const MOJOSHADER_effectPass& pass = fx->techniques[0].passes[0];
    int textures = 0, filters = 0;
    for (unsigned s = 0; s < pass.state_count; ++s) {
        const MOJOSHADER_effectState& state = pass.states[s];
        if (!d3dx_effect_desc::isPassStageState(int(state.type))) continue;
        EXPECT_EQ(state.index, 0u);
        if (int(state.type) == d3dx_effect_desc::kPassStateTexture) {
            ++textures;
            int param = d3dx_effect_desc::textureParamForObject(fx, state.value.valuesI[0]);
            ASSERT_TRUE(param >= 0);
            EXPECT_TRUE(std::strcmp(fx->params[param].value.name, "diffusemap") == 0);
        } else if (int(state.type) - d3dx_effect_desc::kPassStateSamplerBase == MOJOSHADER_SAMP_MINFILTER) {
            ++filters;
            EXPECT_EQ(state.value.valuesI[0], 2);  // D3DTEXF_LINEAR
        }
    }
    EXPECT_EQ(textures, 1);
    EXPECT_EQ(filters, 1);
    MOJOSHADER_deleteEffect(fx);
}

// SetIntArray(BlendState, {0,0,1,5,2}) as the flare sends it: the packed dwords must land in 16-byte slots
// (element j at dword 4j), where the preshader reads BlendState[2]=AlphaBlendEnable, [3]=SrcBlend, [4]=DestBlend.
// Before the fix they were stored packed, so the flare read 0 for all three and drew with blending off.
MINI_TEST(FxResource, PackedScalarArrayIsWrittenInSlots) {
    const uint32_t packed[5] = {0, 0, 1, 5, 2};
    uint32_t slots[20];
    std::memset(slots, 0xAB, sizeof slots);
    d3dx_effect_desc::packedScalarsToSlots(packed, 5, slots);
    for (int j = 0; j < 5; ++j) EXPECT_EQ(slots[4 * j], packed[j]);
    for (int j = 0; j < 5; ++j)
        for (int c = 1; c < 4; ++c) EXPECT_EQ(slots[4 * j + c], 0u);
    EXPECT_EQ(slots[8], 1u);
    EXPECT_EQ(slots[12], 5u);
    EXPECT_EQ(slots[16], 2u);
}

// MW passes one ID3DXEffectPool to every D3DXCreateEffectFromResourceA, and its effects declare the render-state
// parameters `shared` (flags dword of the parameter, D3DX_PARAMETER_SHARED). The game sets ColorWriteMode on the world
// effect only; the car effect reads the pool's value. Without sharing, the car's ColorWriteMode stayed 0 and every car
// draw had colour writes off. The flags are read from the binary, one per parameter, in MojoShader's order.
MINI_TEST(FxResource, CarRenderStateParametersAreShared) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    for (const char* name : {"IDI_CAR_FX", "IDI_WORLD_FX"}) {
        std::vector<uint8_t> data;
        ASSERT_TRUE(findResource(image, 10, name, data));
        MOJOSHADER_effectShaderContext ctx{};
        const MOJOSHADER_effect* fx = compileNamed(data, ctx);
        ASSERT_TRUE(fx != nullptr);
        const std::vector<uint32_t> flags = d3dx_effect_desc::parameterFlags(data.data(), uint32_t(data.size()));
        ASSERT_TRUE(flags.size() == size_t(fx->param_count));
        int shared = 0;
        for (int p = 0; p < fx->param_count; ++p) {
            const char* n = fx->params[p].value.name;
            const bool isShared = (flags[p] & d3dx_effect_desc::kParameterShared) != 0;
            if (!std::strcmp(n, "ColorWriteMode") || !std::strcmp(n, "Cull_Mode") || !std::strcmp(n, "BlendState")) {
                EXPECT_TRUE(isShared);
                ++shared;
            }
            if (!std::strcmp(n, "WorldViewProj") || !std::strcmp(n, "diffusemap")) EXPECT_FALSE(isShared);
        }
        EXPECT_EQ(shared, 3);
        MOJOSHADER_deleteEffect(fx);
    }
    // Not an effect: no flags.
    const uint8_t junk[16] = {1, 2, 3, 4};
    EXPECT_TRUE(d3dx_effect_desc::parameterFlags(junk, sizeof junk).empty());
}

// MW's effects declare WorldViewProj MATRIX_ROWS, their vs_1_1 shaders read it MATRIX_COLUMNS (dp4 against c0..c3):
// D3DX uploads the transpose. MojoShader copied the rows, so every race draw used a transposed WorldViewProj (the world
// as streaks running to one vanishing point). Register j must hold column j of the matrix the game set.
MINI_TEST(FxResource, RowMatrixReadByColumnsIsTransposed) {
    float values[16];
    for (int i = 0; i < 16; ++i) values[i] = float(i + 1);  // row r, column c = 4r + c + 1
    MOJOSHADER_effectValue param{};
    param.type.parameter_class = MOJOSHADER_SYMCLASS_MATRIX_ROWS;
    param.type.parameter_type = MOJOSHADER_SYMTYPE_FLOAT;
    param.type.rows = 4;
    param.type.columns = 4;
    param.value_count = 16;
    param.valuesF = values;
    MOJOSHADER_symbol symbol{};
    symbol.register_set = MOJOSHADER_SYMREGSET_FLOAT4;
    symbol.register_index = 4;
    symbol.register_count = 3;  // float4x3 use: three columns
    symbol.info.parameter_class = MOJOSHADER_SYMCLASS_MATRIX_COLUMNS;
    EXPECT_TRUE(d3dx_effect_desc::matrixNeedsTranspose(param, symbol));
    float registers[8 * 4];
    std::memset(registers, 0, sizeof registers);
    registers[7 * 4] = 99.0f;
    d3dx_effect_desc::writeMatrixColumns(param, symbol, registers, 8);
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 4; ++row) EXPECT_EQ(registers[(4 + column) * 4 + row], values[row * 4 + column]);
    EXPECT_EQ(registers[7 * 4], 99.0f);  // the fourth column is not part of the symbol
    EXPECT_EQ(registers[0], 0.0f);
    // Same class on both sides (or a vector): copied as stored, nothing to rewrite.
    symbol.info.parameter_class = MOJOSHADER_SYMCLASS_MATRIX_ROWS;
    EXPECT_FALSE(d3dx_effect_desc::matrixNeedsTranspose(param, symbol));
    param.type.parameter_class = MOJOSHADER_SYMCLASS_VECTOR;
    symbol.info.parameter_class = MOJOSHADER_SYMCLASS_MATRIX_COLUMNS;
    EXPECT_FALSE(d3dx_effect_desc::matrixNeedsTranspose(param, symbol));
}

// The game data the rule above is for: in IDI_WORLD_FX, IDI_CAR_FX and IDI_SKYBOX_FX the effect parameter
// WorldViewProj is MATRIX_ROWS and every shader constant of that name is MATRIX_COLUMNS.
MINI_TEST(FxResource, WorldViewProjIsUploadedTransposed) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    for (const char* name : {"IDI_WORLD_FX", "IDI_CAR_FX", "IDI_SKYBOX_FX"}) {
        std::vector<uint8_t> data;
        ASSERT_TRUE(findResource(image, 10, name, data));
        MOJOSHADER_effectShaderContext ctx{};
        const MOJOSHADER_effect* fx = compileNamed(data, ctx);
        ASSERT_TRUE(fx != nullptr);
        int param = -1;
        for (int p = 0; p < fx->param_count; ++p)
            if (!std::strcmp(fx->params[p].value.name, "WorldViewProj")) param = p;
        ASSERT_TRUE(param >= 0);
        EXPECT_EQ(int(fx->params[param].value.type.parameter_class), int(MOJOSHADER_SYMCLASS_MATRIX_ROWS));
        int symbols = 0;
        for (int o = 0; o < fx->object_count; ++o) {
            const MOJOSHADER_effectObject& object = fx->objects[o];
            if (object.type != MOJOSHADER_SYMTYPE_VERTEXSHADER && object.type != MOJOSHADER_SYMTYPE_PIXELSHADER) continue;
            if (object.shader.is_preshader || !object.shader.shader) continue;
            const MOJOSHADER_parseData* pd = ctx.getParseData(object.shader.shader);
            for (int i = 0; pd && i < pd->symbol_count; ++i) {
                if (std::strcmp(pd->symbols[i].name, "WorldViewProj")) continue;
                ++symbols;
                EXPECT_TRUE(d3dx_effect_desc::matrixNeedsTranspose(fx->params[param].value, pd->symbols[i]));
            }
        }
        EXPECT_TRUE(symbols > 0);
        MOJOSHADER_deleteEffect(fx);
    }
}

// ----- effect calls queued for the render thread (d3dx_effect_desc::effectDeferredCall, Task 7 performance) -----
// No speed.exe needed: the classification only looks at the method number and the guest arguments.
namespace {
using d3dx_effect_desc::EffectDeferral;
constexpr uint32_t kHandle = d3dx_effect_desc::kEffectHandleBase + 5, kGuestData = 0x00401000u;
d3dx_effect_desc::EffectDeferredCall classify(uint32_t method, uint32_t a1, uint32_t a2 = 0, uint32_t a3 = 0, uint32_t a4 = 0) {
    const uint32_t args[9] = {0x10b70000u, a1, a2, a3, a4, 0, 0, 0, 0};
    return d3dx_effect_desc::effectDeferredCall(method, args);
}
}  // namespace

// The methods the race issues most (device log: m34 SetVector, m38 SetMatrix, m30 SetFloat, m26 SetInt,
// m28 SetIntArray, m52 SetTexture) are queued with the bytes they read and the stdcall argument count.
MINI_TEST(EffectDeferral, ParameterSettersAreQueuedWithTheirBytes) {
    auto vector = classify(34, kHandle, kGuestData);
    EXPECT_TRUE(vector.kind == EffectDeferral::Setter);
    EXPECT_EQ(vector.argumentCount, 3u); EXPECT_EQ(vector.dataArg, 2u); EXPECT_EQ(vector.dataBytes, 16u);
    auto matrix = classify(38, kHandle, kGuestData);
    EXPECT_TRUE(matrix.kind == EffectDeferral::Setter);
    EXPECT_EQ(matrix.argumentCount, 3u); EXPECT_EQ(matrix.dataBytes, 64u);
    EXPECT_FALSE(matrix.changesDeviceState);
    for (uint32_t m : {22u, 26u, 30u}) {  // SetBool / SetInt / SetFloat: the value is the argument itself
        auto c = classify(m, kHandle, 0x3f800000u);
        EXPECT_TRUE(c.kind == EffectDeferral::Setter);
        EXPECT_EQ(c.argumentCount, 3u); EXPECT_EQ(c.dataArg, 0u);
    }
    auto ints = classify(28, kHandle, kGuestData, 3);
    EXPECT_TRUE(ints.kind == EffectDeferral::Setter);
    EXPECT_EQ(ints.argumentCount, 4u); EXPECT_EQ(ints.dataBytes, 12u);
    auto matrices = classify(40, kHandle, kGuestData, 4);
    EXPECT_EQ(matrices.dataBytes, 256u);
    auto raw = classify(78, kHandle, kGuestData, 8, 24);
    EXPECT_TRUE(raw.kind == EffectDeferral::Setter);
    EXPECT_EQ(raw.argumentCount, 5u); EXPECT_EQ(raw.dataBytes, 24u);
    auto texture = classify(52, kHandle, 0x0bad0000u);
    EXPECT_TRUE(texture.kind == EffectDeferral::Setter);
    EXPECT_EQ(texture.argumentCount, 3u); EXPECT_EQ(texture.dataArg, 0u);
}

// m63 Begin, m64 BeginPass, m65 CommitChanges, m66 EndPass, m67 End: commands that change device state on the render
// thread (the caller forgets its redundant-state shadow); SetTechnique only selects.
MINI_TEST(EffectDeferral, PassCommandsAreQueuedAndChangeDeviceState) {
    const uint32_t methods[] = {63, 64, 65, 66, 67}, counts[] = {3, 2, 1, 1, 1};
    for (int i = 0; i < 5; ++i) {
        auto c = classify(methods[i], 0, 0);
        EXPECT_TRUE(c.kind == EffectDeferral::Command);
        EXPECT_EQ(c.argumentCount, counts[i]);
        EXPECT_TRUE(c.changesDeviceState);
    }
    auto technique = classify(58, kHandle);
    EXPECT_TRUE(technique.kind == EffectDeferral::Command);
    EXPECT_EQ(technique.argumentCount, 2u);
    EXPECT_FALSE(technique.changesDeviceState);
}

// Handle lookups in the tables fixed at creation (race: m12 GetTechnique ~8 a frame after the setters were queued).
MINI_TEST(EffectDeferral, HandleLookupsAreAnsweredWithoutQueue) {
    const uint32_t methods[] = {8, 12, 14, 59}, counts[] = {3, 2, 3, 1};
    for (int i = 0; i < 4; ++i) {
        auto c = classify(methods[i], methods[i] == 8 ? 0u : kHandle, 1);
        EXPECT_TRUE(c.kind == EffectDeferral::Answer);
        EXPECT_EQ(c.argumentCount, counts[i]);
        EXPECT_EQ(c.dataArg, 0u);
    }
}

// What returns data to the game, names a parameter by guest string, or has a null or oversized source stays synchronous.
MINI_TEST(EffectDeferral, GettersNamesAndBadArgumentsStaySynchronous) {
    for (uint32_t m : {3u, 4u, 5u, 6u, 9u, 13u, 15u, 18u, 19u, 21u, 23u, 25u, 27u, 29u, 31u, 33u, 35u,
                       37u, 39u, 41u, 42u, 53u, 60u, 61u, 62u, 68u})
        EXPECT_TRUE(classify(m, kHandle, kGuestData, 1).kind == EffectDeferral::Sync);
    EXPECT_TRUE(classify(38, 0x00402000u, kGuestData).kind == EffectDeferral::Sync);  // parameter by name
    EXPECT_TRUE(classify(58, 0x00402000u).kind == EffectDeferral::Sync);              // technique by name
    EXPECT_TRUE(classify(8, kHandle, 0).kind == EffectDeferral::Sync);                // member of a struct parameter
    EXPECT_TRUE(classify(14, 0x00402000u, 0).kind == EffectDeferral::Sync);           // pass of a technique by name
    EXPECT_TRUE(classify(38, kHandle, 0).kind == EffectDeferral::Sync);               // null matrix
    EXPECT_TRUE(classify(46, kHandle, kGuestData, 0).kind == EffectDeferral::Sync);   // empty transpose array
    EXPECT_TRUE(classify(46, kHandle, kGuestData, 257).kind == EffectDeferral::Sync);
    EXPECT_TRUE(classify(20, kHandle, kGuestData, 128u * 1024u).kind == EffectDeferral::Sync);  // over the copy limit
    EXPECT_TRUE(classify(40, kHandle, kGuestData, 0x08000000u).kind == EffectDeferral::Sync);  // count overflow
}


// Light, colour and fog constants of every race effect (Task 7 iluminacao escura). Each float constant the vertex or pixel
// shaders read, matched with the effect parameter of the same name: a MATRIX_ROWS parameter read as MATRIX_COLUMNS is
// the one case that needs a rewrite (matrixNeedsTranspose); a vector or scalar is copied as D3DX stores it (a vector is
// always 4 dwords, SetVector writes x y z w straight into the register). Nothing else may differ in class or shape,
// and no constant may read past the parameter's storage.
MINI_TEST(FxResource, LightingConstantsOfRaceEffectsAreUploadedLikeD3DX) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    int vectors = 0, matrices = 0, transposed = 0;
    for (const char* name : {"IDI_WORLD_FX", "IDI_CAR_FX", "IDI_SKYBOX_FX", "IDI_WORLDNORMALMAP_FX", "IDI_WORLDREFLECT_FX",
                             "IDI_WORLDNOFOG_FX", "IDI_WORLDNORMALMAPNOFOG_FX", "IDI_WORLDPRELIT_FX", "IDI_WORLDBONE_FX",
                             "IDI_TREE_FX", "IDI_PARTICLES_FX", "IDI_GLOSSYWINDOW_FX", "IDI_SHADOW_CG_FX"}) {
        std::vector<uint8_t> data;
        ASSERT_TRUE(findResource(image, 10, name, data));
        MOJOSHADER_effectShaderContext ctx{};
        const MOJOSHADER_effect* fx = compileNamed(data, ctx);
        ASSERT_TRUE(fx != nullptr);
        for (int o = 0; o < fx->object_count; ++o) {
            const MOJOSHADER_effectObject& object = fx->objects[o];
            if (object.type != MOJOSHADER_SYMTYPE_VERTEXSHADER && object.type != MOJOSHADER_SYMTYPE_PIXELSHADER) continue;
            if (object.shader.is_preshader || !object.shader.shader) continue;
            const MOJOSHADER_parseData* pd = ctx.getParseData(object.shader.shader);
            for (int i = 0; pd && i < pd->symbol_count; ++i) {
                const MOJOSHADER_symbol& symbol = pd->symbols[i];
                if (symbol.register_set != MOJOSHADER_SYMREGSET_FLOAT4) continue;
                int param = -1;
                for (int p = 0; p < fx->param_count; ++p)
                    if (!std::strcmp(fx->params[p].value.name, symbol.name)) param = p;
                ASSERT_TRUE(param >= 0);
                const MOJOSHADER_effectValue& value = fx->params[param].value;
                EXPECT_TRUE(value.valuesF != nullptr);
                EXPECT_TRUE(symbol.register_count * 4u <= value.value_count);  // no read past the parameter
                const bool symbolMatrix = symbol.info.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_ROWS ||
                                          symbol.info.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_COLUMNS;
                const bool paramMatrix = value.type.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_ROWS ||
                                         value.type.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_COLUMNS;
                EXPECT_EQ(symbolMatrix, paramMatrix);
                if (symbolMatrix) {
                    ++matrices;
                    // The effects store every matrix by rows, the vs_1_1 constant tables read them by columns.
                    EXPECT_EQ(int(value.type.parameter_class), int(MOJOSHADER_SYMCLASS_MATRIX_ROWS));
                    EXPECT_EQ(int(symbol.info.parameter_class), int(MOJOSHADER_SYMCLASS_MATRIX_COLUMNS));
                    EXPECT_TRUE(d3dx_effect_desc::matrixNeedsTranspose(value, symbol));
                    ++transposed;
                } else {
                    ++vectors;
                    EXPECT_FALSE(d3dx_effect_desc::matrixNeedsTranspose(value, symbol));
                    EXPECT_EQ(int(value.type.parameter_type), int(MOJOSHADER_SYMTYPE_FLOAT));
                    EXPECT_EQ(value.value_count, 4u * (value.type.elements ? value.type.elements : 1u));
                }
            }
        }
        MOJOSHADER_deleteEffect(fx);
    }
    EXPECT_TRUE(vectors > 50);
    EXPECT_EQ(matrices, transposed);
}

// IDI_CAR_FX reads LocalColourMatrix as c7..c9 and takes light i's colour from (c7.i, c8.i, c9.i) (row i of the matrix
// the game sets) and LocalDirectionMatrix as c10..c12 with dp3(normal, c) (columns): the registers must be the columns.
MINI_TEST(FxResource, CarLightMatricesAreWrittenAsColumns) {
    const char* path = speedExePath();
    if (!path) { std::printf("SKIP: NFSMW_SPEED_EXE not set\n"); return; }
    std::vector<uint8_t> image = readFile(path);
    std::vector<uint8_t> data;
    ASSERT_TRUE(findResource(image, 10, "IDI_CAR_FX", data));
    MOJOSHADER_effectShaderContext ctx{};
    const MOJOSHADER_effect* fx = compileNamed(data, ctx);
    ASSERT_TRUE(fx != nullptr);
    int checked = 0;
    for (const char* matrixName : {"LocalColourMatrix", "LocalDirectionMatrix", "WorldView"}) {
        int param = -1;
        for (int p = 0; p < fx->param_count; ++p)
            if (!std::strcmp(fx->params[p].value.name, matrixName)) param = p;
        ASSERT_TRUE(param >= 0);
        MOJOSHADER_effectValue value = fx->params[param].value;
        float rowsOfGame[16];
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) rowsOfGame[r * 4 + c] = float(10 * (r + 1) + c + 1);  // row r, column c
        value.valuesF = rowsOfGame;
        for (int o = 0; o < fx->object_count; ++o) {
            const MOJOSHADER_effectObject& object = fx->objects[o];
            if (object.type != MOJOSHADER_SYMTYPE_VERTEXSHADER || object.shader.is_preshader || !object.shader.shader) continue;
            const MOJOSHADER_parseData* pd = ctx.getParseData(object.shader.shader);
            for (int i = 0; pd && i < pd->symbol_count; ++i) {
                if (std::strcmp(pd->symbols[i].name, matrixName)) continue;
                const MOJOSHADER_symbol& symbol = pd->symbols[i];
                ASSERT_TRUE(symbol.register_count == 3);
                float registers[32 * 4] = {};
                d3dx_effect_desc::writeMatrixColumns(value, symbol, registers, 32);
                for (unsigned column = 0; column < 3; ++column)
                    for (unsigned row = 0; row < 4; ++row)
                        EXPECT_EQ(registers[(symbol.register_index + column) * 4 + row], rowsOfGame[row * 4 + column]);
                ++checked;
            }
        }
    }
    EXPECT_TRUE(checked >= 3);
    MOJOSHADER_deleteEffect(fx);
}

namespace {
// "def c1, 1, 1, 1, 2 / mul r0, c0, c1" for ps_1_1, or the same written to oC0 for ps_2_0, as GLSL ES.
std::string constantShader(bool ps11) {
    const uint32_t one = 0x3F800000u, two = 0x40000000u;
    std::vector<uint32_t> code;
    if (ps11) code = {0xFFFF0101u, 0x00000051u, 0xA00F0001u, one, one, one, two, 0x00000005u, 0x800F0000u, 0xA0E40000u, 0xA0E40001u, 0x0000FFFFu};
    else code = {0xFFFF0200u, 0x05000051u, 0xA00F0001u, one, one, one, two, 0x03000005u, 0x800F0000u, 0xA0E40000u, 0xA0E40001u,
                 0x02000001u, 0x800F0800u, 0x80E40000u, 0x0000FFFFu};
    const MOJOSHADER_parseData* pd = MOJOSHADER_parse(MOJOSHADER_PROFILE_GLSLES, nullptr, reinterpret_cast<const unsigned char*>(code.data()),
                                                      static_cast<unsigned>(code.size() * 4), nullptr, 0, nullptr, 0, nullptr, nullptr, nullptr);
    std::string out = pd->error_count ? std::string("error: ") + pd->errors[0].error : std::string(pd->output);
    MOJOSHADER_freeParseData(pd);
    return out;
}
}  // namespace

// Direct3D limits every ps_1_x constant to [-1, 1], both "def" ones and the ones the game sets. The building shadows on the
// road (alpha = texture * 0.9 * c1.w, with c1.w = 2 in the bytecode) were fully opaque, black asphalt, without the limit.
MINI_TEST(ShaderConstants, PixelShader1ConstantsAreLimitedToOne) {
    const std::string ps11 = constantShader(true);
    EXPECT_TRUE(ps11.find("ps_c1 = vec4(1.0, 1.0, 1.0, 1.0)") != std::string::npos);
    EXPECT_TRUE(ps11.find("#define ps_c0 clamp(ps_uniforms_vec4[0], -1.0, 1.0)") != std::string::npos);
    const std::string ps20 = constantShader(false);
    EXPECT_TRUE(ps20.find("ps_c1 = vec4(1.0, 1.0, 1.0, 2.0)") != std::string::npos);
    EXPECT_TRUE(ps20.find("#define ps_c0 ps_uniforms_vec4[0]") != std::string::npos);
}

MINI_TEST_MAIN()
