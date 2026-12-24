#include <array>
// ID3DXEffect over the host D3D9 device. See d3dx_effect.h for the design.
//
// MojoShader parses the effect and keeps parameters, techniques and passes. This file supplies what MojoShader
// leaves to the backend: shader creation on the device (compileShader), binding (bindShaders), constant upload
// (unmapUniformBufferMemory), render and sampler states and textures of a pass, and the guest method table.
// Unimplemented methods return E_NOTIMPL and log once with their vtable number.
#include "d3dx_effect.h"
#include "d3dx_effect_desc.h"

#include <d3d9.h>
#include "mojoshader.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

// Provided by d3d9_bridge.cpp: guest memory, guest COM handles and guest handle creation.
void* d3dGuestPointer(uint32_t address);
IUnknown* d3dGuestNative(uint32_t handle);
uint32_t d3dGuestWrap(IUnknown* native, uint32_t kind);
uint32_t d3dGuestCopyString(const char* text);  // guest copy of a host string
void d3dGuestFree(uint32_t address);

#if defined(NFS_R36S)
namespace rt { void runOnRenderThread(std::function<void()> fn); }  // d3d9_render_thread.inc
#endif

// The device is touched only from the render thread on R36S, where it owns the GL context (d3d9_render_thread.inc).
// Effect calls run on the guest thread, or on the render thread when the guest's kind-16 call is dispatched there
// (Begin's state save reaches here through MojoShader). The hop runs inline on the render thread.
static void onDevice(const std::function<void()>& fn) {
#if defined(NFS_R36S)
    rt::runOnRenderThread(fn);
#else
    fn();
#endif
}

// Device calls the effect layer makes for one pass, collected on the guest thread (the states are evaluated there, as
// before) and applied with a single hop to the render thread. A hop per state was a round trip each, and each hop also
// flushes the GL state shadow (forgetShadow), so the batch is both fewer waits and fewer re-validations.
enum : uint8_t { kOpTexture, kOpSamplerState, kOpRenderState };
// A texture operation keeps its texture parameter in `value` (index + 1, 0 = none), see EffectObject::applyPassStates.
struct DeviceOp { uint8_t kind; uint32_t stage; uint32_t type; uint32_t value; IUnknown* texture; };
static void runDeviceOps(IDirect3DDevice9* device, const std::vector<DeviceOp>& ops) {
    if (ops.empty()) return;
    onDevice([&] {
        for (const DeviceOp& op : ops) {
            switch (op.kind) {
                case kOpTexture: device->SetTexture(op.stage, op.texture ? static_cast<IDirect3DBaseTexture9*>(op.texture) : nullptr); break;
                case kOpSamplerState: device->SetSamplerState(op.stage, D3DSAMPLERSTATETYPE(op.type), op.value); break;
                case kOpRenderState: device->SetRenderState(D3DRENDERSTATETYPE(op.type), op.value); break;
            }
        }
    });
}

namespace {

constexpr uint32_t kKindDevice = 2;
constexpr uint32_t kOK = 0, kFalse = 1;
constexpr uint32_t kFail = 0x80004005u, kNotImpl = 0x80004001u, kNoInterface = 0x80004002u;
constexpr uint32_t kInvalidCall = 0x8876086Cu;
constexpr uint32_t kHandleBase = 0xF0000000u;  // handle = kHandleBase + 1 + index into the effect's handle table
constexpr uint32_t kVertexRegisters = 256, kPixelRegisters = 224;
constexpr uint32_t kVertexTextureStage = 257;  // D3DVERTEXTEXTURESAMPLER0

struct StateMap {
    uint32_t mojo;
    uint32_t d3d;
};
// MojoShader's render-state codes are the effect binary's 0-based numbers (mojoshader.h), not D3DRS values.
#define RS(n) {MOJOSHADER_RS_##n, D3DRS_##n}
const StateMap kRenderStates[] = {
    RS(ZENABLE), RS(FILLMODE), RS(SHADEMODE), RS(ZWRITEENABLE), RS(ALPHATESTENABLE), RS(LASTPIXEL),
    RS(SRCBLEND), RS(DESTBLEND), RS(CULLMODE), RS(ZFUNC), RS(ALPHAREF), RS(ALPHAFUNC), RS(DITHERENABLE),
    RS(ALPHABLENDENABLE), RS(FOGENABLE), RS(SPECULARENABLE), RS(FOGCOLOR), RS(FOGTABLEMODE), RS(FOGSTART),
    RS(FOGEND), RS(FOGDENSITY), RS(RANGEFOGENABLE), RS(STENCILENABLE), RS(STENCILFAIL), RS(STENCILZFAIL),
    RS(STENCILPASS), RS(STENCILFUNC), RS(STENCILREF), RS(STENCILMASK), RS(STENCILWRITEMASK), RS(TEXTUREFACTOR),
    RS(WRAP0), RS(WRAP1), RS(WRAP2), RS(WRAP3), RS(WRAP4), RS(WRAP5), RS(WRAP6), RS(WRAP7), RS(WRAP8),
    RS(WRAP9), RS(WRAP10), RS(WRAP11), RS(WRAP12), RS(WRAP13), RS(WRAP14), RS(WRAP15), RS(CLIPPING),
    RS(LIGHTING), RS(AMBIENT), RS(FOGVERTEXMODE), RS(COLORVERTEX), RS(LOCALVIEWER), RS(NORMALIZENORMALS),
    RS(DIFFUSEMATERIALSOURCE), RS(SPECULARMATERIALSOURCE), RS(AMBIENTMATERIALSOURCE),
    RS(EMISSIVEMATERIALSOURCE), RS(VERTEXBLEND), RS(CLIPPLANEENABLE), RS(POINTSIZE), RS(POINTSIZE_MIN),
    RS(POINTSPRITEENABLE), RS(POINTSCALEENABLE), RS(POINTSCALE_A), RS(POINTSCALE_B), RS(POINTSCALE_C),
    RS(MULTISAMPLEANTIALIAS), RS(MULTISAMPLEMASK), RS(PATCHEDGESTYLE), RS(DEBUGMONITORTOKEN),
    RS(POINTSIZE_MAX), RS(INDEXEDVERTEXBLENDENABLE), RS(COLORWRITEENABLE), RS(TWEENFACTOR), RS(BLENDOP),
    RS(POSITIONDEGREE), RS(NORMALDEGREE), RS(SCISSORTESTENABLE), RS(SLOPESCALEDEPTHBIAS),
    RS(ANTIALIASEDLINEENABLE), RS(MINTESSELLATIONLEVEL), RS(MAXTESSELLATIONLEVEL), RS(ADAPTIVETESS_X),
    RS(ADAPTIVETESS_Y), RS(ADAPTIVETESS_Z), RS(ADAPTIVETESS_W), RS(ENABLEADAPTIVETESSELLATION),
    RS(TWOSIDEDSTENCILMODE), RS(CCW_STENCILFAIL), RS(CCW_STENCILZFAIL), RS(CCW_STENCILPASS),
    RS(CCW_STENCILFUNC), RS(COLORWRITEENABLE1), RS(COLORWRITEENABLE2), RS(COLORWRITEENABLE3), RS(BLENDFACTOR),
    RS(SRGBWRITEENABLE), RS(DEPTHBIAS), RS(SEPARATEALPHABLENDENABLE), RS(SRCBLENDALPHA), RS(DESTBLENDALPHA),
    RS(BLENDOPALPHA),
};
#undef RS
#define SS(n) {MOJOSHADER_SAMP_##n, D3DSAMP_##n}
const StateMap kSamplerStates[] = {
    SS(ADDRESSU), SS(ADDRESSV), SS(ADDRESSW), SS(BORDERCOLOR), SS(MAGFILTER), SS(MINFILTER), SS(MIPFILTER),
    SS(MIPMAPLODBIAS), SS(MAXMIPLEVEL), SS(MAXANISOTROPY), SS(SRGBTEXTURE), SS(ELEMENTINDEX), SS(DMAPOFFSET),
};
#undef SS

bool mapState(const StateMap* table, size_t count, uint32_t mojo, uint32_t& d3d) {
    for (size_t i = 0; i < count; ++i)
        if (table[i].mojo == mojo) {
            d3d = table[i].d3d;
            return true;
        }
    return false;
}

constexpr uint32_t kMethodCount = d3dx_effect_method::kCount;

// Logs one line the first time a vtable method is called, so the numbering can be checked in the guest log.
void logFirstCall(uint32_t method, const char* what) {
    static uint8_t seen[kMethodCount];
    if (method < kMethodCount && !seen[method]) {
        seen[method] = 1;
        std::fprintf(stderr, "[d3dx] ID3DXEffect method %u: %s\n", method, what);
    }
}

// A shader known to MojoShader. Created by compileShader (owns the device shader and the parse) or wrapped around
// a shader the guest bound before the effect (`foreign`, owns one device reference only).
struct ShaderObject {
    IDirect3DVertexShader9* vs = nullptr;
    IDirect3DPixelShader9* ps = nullptr;
    const MOJOSHADER_parseData* parse = nullptr;
    // Constant-table symbols whose matrix parameter is uploaded transposed (symbol, parameter index); found on first bind.
    std::vector<std::pair<const MOJOSHADER_symbol*, int>> transposed;
    bool transposedKnown = false;
    uint32_t floatRegisters = kVertexRegisters;  // it reads none from here on (all: a shader that is not the effect's)
};

void releaseShader(ShaderObject* shader) {
    if (!shader) return;
    if (shader->vs) shader->vs->Release();
    if (shader->ps) shader->ps->Release();
    delete shader;
}

enum class HandleKind : uint8_t { Parameter, Technique, Pass, Annotation };
struct Handle {
    HandleKind kind;
    uint32_t a;  // parameter index, technique index (a pass: its technique index), annotation: index into `annotations`
    uint32_t b;  // pass index
};

// The annotations of one parameter, technique or pass, and the handles made for them.
struct AnnotationList {
    const MOJOSHADER_effectAnnotation* values = nullptr;
    uint32_t count = 0;
    std::vector<uint32_t> handles;
};

class PoolObject;
class EffectObject;
// Stamp of the last write to each parameter (EffectObject::stampParam): a cached state expression result is valid
// while none of the parameters it reads was stamped after it was computed.
static uint64_t g_fxStamp = 1;
void poolLeave(PoolObject* pool, EffectObject* effect);

class EffectObject final : public IUnknown {
public:
    explicit EffectObject(IDirect3DDevice9* device) : device(device) { device->AddRef(); }
    ~EffectObject() {
        if (pool) poolLeave(pool, this);
        if (fx) MOJOSHADER_deleteEffect(fx);
        for (IUnknown* texture : textures)
            if (texture) texture->Release();
        for (ShaderObject* shader : foreign) releaseShader(shader);
        for (auto& entry : guestStrings) d3dGuestFree(entry.second);
        device->Release();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
        if (out) *out = nullptr;
        return kNoInterface;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = --refs;
        if (!left) delete this;
        return left;
    }

    IDirect3DDevice9* device;
    ULONG refs = 1;
    MOJOSHADER_effect* fx = nullptr;
    const char* error = "D3DX effect error";
    std::vector<Handle> handles;
    std::vector<uint32_t> parameterHandles, techniqueHandles;
    std::vector<std::vector<uint32_t>> passHandles;
    std::vector<MOJOSHADER_effectAnnotation*> annotations;  // per annotation handle (Handle::a)
    std::map<uint32_t, AnnotationList> annotationLists;      // by the handle of the parameter, technique or pass
    // Pass and sampler states computed from parameters ("CullMode = Cull_Mode;"), by the state value they replace.
    std::map<const MOJOSHADER_effectValue*, const MOJOSHADER_effectExpression*> stateExpressions;
    struct ExprCache { float result[4] = {0, 0, 0, 0}; uint64_t stamp = 0; bool valid = false; };
    std::map<const MOJOSHADER_effectValue*, ExprCache> exprCache;
    std::vector<uint64_t> paramStamp;  // per parameter index: g_fxStamp of its last write (0 = never written)
    void stampParam(int index) {
        if (index < 0) return;
        if (size_t(index) >= paramStamp.size()) paramStamp.resize(size_t(index) + 1, 0);
        paramStamp[size_t(index)] = ++g_fxStamp;
    }
    bool exprStale(const MOJOSHADER_effectExpression* e, uint64_t stamp) const {
        for (uint32_t j = 0; j < e->param_count; ++j) {
            const int p = e->params[j];
            if (p < 0) return true;
            if (size_t(p) < paramStamp.size() && paramStamp[size_t(p)] > stamp) return true;
        }
        return false;
    }
    bool warnedExpression = false;
    std::map<const char*, uint32_t> guestStrings;  // guest copies of MojoShader names, made once and freed with the effect
    std::vector<IUnknown*> textures;  // per parameter index, owned references (set through SetTexture)
    // Device calls of the pass states applied before, one list per set of state arrays (MojoShader's arrays do not change
    // after the parse, so their addresses name them). A list is reused until a parameter that a state expression reads
    // changes value (stateEpoch); its textures are read from `textures` on every use. Before, any write to any
    // parameter of any effect (a matrix, every draw) discarded the list: 12% of the render thread in a race.
    struct PassList {
        MOJOSHADER_effectStateChanges key{};
        uint64_t epoch = 0;
        std::vector<DeviceOp> ops;
    };
    static constexpr size_t kMaxPassLists = 32;
    std::vector<PassList> passLists;
    size_t passListLast = 0, passListNext = 0;
    uint64_t stateEpoch = 1;
    std::vector<uint8_t> stateParams;  // per parameter index: its value can change a pass or sampler state
    void buildPassOps(std::vector<DeviceOp>& ops);
    // Every write to a parameter value goes through here (the caller clamps offset + bytes to the parameter).
    void writeParam(int index, const void* data, uint32_t offset, uint32_t bytes) {
        MOJOSHADER_effectParam& param = fx->params[index];
        if (stateParams[size_t(index)] &&
            (!param.value.values || std::memcmp(static_cast<const char*>(param.value.values) + offset, data, bytes) != 0))
            ++stateEpoch;
        MOJOSHADER_effectSetRawValueHandle(&param, data, offset, bytes);
        stampParam(index);
    }
    std::vector<ShaderObject*> foreign;  // shaders read back from the device for BeginPass/Begin, reused by identity
    float vsRegisters[kVertexRegisters * 4] = {};
    float psRegisters[kPixelRegisters * 4] = {};
    int vsInts[16 * 4] = {}, psInts[16 * 4] = {};
    unsigned char vsBools[16] = {}, psBools[16] = {};
    MOJOSHADER_effectStateChanges changes{};
    bool warnedRawClamp = false;
    PoolObject* pool = nullptr;      // the effect pool it was created in (holds a reference), or null
    std::vector<uint32_t> paramFlags;  // per parameter: D3DX_PARAMETER_* flags from the effect binary
    // Per shared parameter, the same parameter in the pool's other effects; rebuilt when the pool's members change.
    std::vector<std::vector<std::pair<EffectObject*, int>>> twins;
    uint32_t twinsGeneration = ~0u;
    // The technique the game selected last, as seen by the game thread: SetTechnique queued or run, never from a
    // queued call executing later on the render thread (prepareDeferred answers Begin and BeginPass with it).
    int gameTechnique = -1;
    // A shared parameter whose values can be copied between effects (bool, int, float; not textures or samplers).
    bool sharedValue(int index) const {
        return index >= 0 && size_t(index) < paramFlags.size() && (paramFlags[index] & d3dx_effect_desc::kParameterShared) &&
               fx->params[index].value.type.parameter_type <= MOJOSHADER_SYMTYPE_FLOAT && fx->params[index].value.values;
    }

    bool build(const uint8_t* data, uint32_t size);
    ShaderObject* compileShader(const unsigned char* tokens, unsigned int size);
    ShaderObject* deviceShader(bool vertex);
    void bind(ShaderObject* vertex, ShaderObject* pixel);
    ShaderObject* boundVertex = nullptr;  // the effect shaders MojoShader bound last (copy_parameter_data fills theirs)
    ShaderObject* boundPixel = nullptr;
    void transposeMatrixConstants(ShaderObject* shader, float* registerFile, uint32_t registerCount);
    void uploadConstants();
    void applyPassStates();
    void applySamplerStates();
    void collectSamplerStates(std::vector<DeviceOp>& ops);
    bool stateValue(const MOJOSHADER_effectValue& value, uint32_t& out);
    int paramByName(const char* name) const;
    uint32_t techniqueCount() const;
    int paramIndex(uint32_t value) const;
    int techniqueIndex(uint32_t value) const;
    uint32_t setRaw(uint32_t value, const void* data, uint32_t offset, uint32_t bytes);
    uint32_t getRaw(uint32_t value, void* data, uint32_t offset, uint32_t bytes);
    uint32_t setScalarArray(uint32_t value, const void* packed, uint32_t count);
    uint32_t getScalarArray(uint32_t value, void* packed, uint32_t count);
    uint32_t guestStringFor(const char* text);
    const Handle* handleOf(uint32_t value, HandleKind kind) const;
    void addAnnotations(uint32_t owner, MOJOSHADER_effectAnnotation* values, uint32_t count);
    const AnnotationList* annotationsOf(uint32_t value) const;
    MOJOSHADER_effectValue* valueOf(uint32_t value) const;
    uint32_t dispatch(uint32_t method, const uint32_t* args, uint32_t* argumentCount);
    uint32_t setFromData(uint32_t method, const uint32_t* args, const void* data);
    void setTextureObject(int index, IUnknown* texture);
    bool prepareDeferred(uint32_t method, const uint32_t* args, uint32_t* argumentCount, uint32_t* result,
                         uint32_t* dataArg, uint32_t* dataBytes, bool* changesDeviceState, bool* answered);
    void runDeferred(uint32_t method, const uint32_t* args, const void* data, IUnknown* texture);
};

// ----- MojoShader backend callbacks (the effect is the shader context) --------------------------------------
EffectObject* ctxOf(const void* ctx) { return static_cast<EffectObject*>(const_cast<void*>(ctx)); }

void* cbCompileShader(const void* ctx, const char*, const unsigned char* tokens, unsigned int size,
                      const MOJOSHADER_swizzle*, unsigned int, const MOJOSHADER_samplerMap*, unsigned int) {
    return ctxOf(ctx)->compileShader(tokens, size);
}
void cbShaderAddRef(void*) {}  // shared shaders are not used by MW's effects; compileShader results live with the effect
void cbDeleteShader(const void* ctx, void* shader) {
    (void)ctx;
    auto* object = static_cast<ShaderObject*>(shader);
    if (object && object->parse) MOJOSHADER_freeParseData(const_cast<MOJOSHADER_parseData*>(object->parse));
    releaseShader(object);
}
MOJOSHADER_parseData* cbGetParseData(void* shader) {
    return const_cast<MOJOSHADER_parseData*>(static_cast<ShaderObject*>(shader)->parse);
}
void cbBindShaders(const void* ctx, void* vertex, void* pixel) {
    ctxOf(ctx)->bind(static_cast<ShaderObject*>(vertex), static_cast<ShaderObject*>(pixel));
}
void cbGetBoundShaders(const void* ctx, void** vertex, void** pixel) {
    EffectObject* e = ctxOf(ctx);
    *vertex = e->deviceShader(true);
    *pixel = e->deviceShader(false);
}
void cbMapUniforms(const void* ctx, float** vsf, int** vsi, unsigned char** vsb, float** psf, int** psi,
                   unsigned char** psb) {
    EffectObject* e = ctxOf(ctx);
    *vsf = e->vsRegisters;
    *vsi = e->vsInts;
    *vsb = e->vsBools;
    *psf = e->psRegisters;
    *psi = e->psInts;
    *psb = e->psBools;
}
void cbUnmapUniforms(const void* ctx) { ctxOf(ctx)->uploadConstants(); }
const char* cbGetError(const void* ctx) { return ctxOf(ctx)->error; }

ShaderObject* EffectObject::compileShader(const unsigned char* tokens, unsigned int size) {
    if (!tokens || size < 4 || (size & 3u)) {
        error = "D3DX effect shader bytecode is empty or misaligned";
        return nullptr;
    }
    std::vector<DWORD> words(size / 4);
    std::memcpy(words.data(), tokens, size);
    const bool vertex = (words[0] >> 16) == 0xFFFEu;
    auto* shader = new ShaderObject;
    HRESULT hr = E_FAIL;
    onDevice([&] {
        hr = vertex ? device->CreateVertexShader(words.data(), &shader->vs)
                    : device->CreatePixelShader(words.data(), &shader->ps);
    });
    if (FAILED(hr)) {
        std::fprintf(stderr, "[d3dx] effect %s shader creation failed: %08x (version token %08x, %u bytes)\n",
                     vertex ? "vertex" : "pixel", unsigned(hr), unsigned(words[0]), unsigned(size));
        error = "D3DX effect shader creation failed";
        releaseShader(shader);
        return nullptr;
    }
    // The same profile as the D3D9 GLES shader path: MojoShader also reads the constant table (symbols) from it.
    shader->parse = MOJOSHADER_parse(MOJOSHADER_PROFILE_GLSLES, nullptr, tokens, size, nullptr, 0, nullptr, 0,
                                     nullptr, nullptr, nullptr);
    if (!shader->parse || shader->parse->error_count > 0) {
        if (shader->parse && shader->parse->error_count > 0)
            std::fprintf(stderr, "[d3dx] effect shader parse: %s\n", shader->parse->errors[0].error);
        error = "D3DX effect shader parse failed";
        if (shader->parse) MOJOSHADER_freeParseData(shader->parse);
        releaseShader(shader);
        return nullptr;
    }
    shader->floatRegisters = d3dx_effect_desc::floatRegistersRead(shader->parse, kVertexRegisters);
    return shader;
}

// The shader the device currently has bound, as a shader object that MojoShader can bind back. Objects are kept per
// native shader, so repeated BeginPass calls do not grow the list.
ShaderObject* EffectObject::deviceShader(bool vertex) {
    IDirect3DVertexShader9* vs = nullptr;
    IDirect3DPixelShader9* ps = nullptr;
    onDevice([&] {
        if (vertex) device->GetVertexShader(&vs);
        else device->GetPixelShader(&ps);
    });
    if (!vs && !ps) return nullptr;
    for (ShaderObject* shader : foreign) {
        if ((vertex && shader->vs == vs) || (!vertex && shader->ps == ps)) {
            if (vs) vs->Release();
            if (ps) ps->Release();
            return shader;
        }
    }
    auto* shader = new ShaderObject;
    shader->vs = vs;
    shader->ps = ps;
    foreign.push_back(shader);  // keeps the device reference until the effect is destroyed
    return shader;
}

void EffectObject::bind(ShaderObject* vertex, ShaderObject* pixel) {
    boundVertex = vertex;
    boundPixel = pixel;
    onDevice([&] {
        device->SetVertexShader(vertex ? vertex->vs : nullptr);
        device->SetPixelShader(pixel ? pixel->ps : nullptr);
    });
}

// MojoShader copied the parameters into the register files by their stored rows; the constants the shader reads by
// columns get the transpose, as D3DX writes them (d3dx_effect_desc::matrixNeedsTranspose).
void EffectObject::transposeMatrixConstants(ShaderObject* shader, float* registerFile, uint32_t registerCount) {
    if (!shader || !shader->parse || !fx) return;
    if (!shader->transposedKnown) {
        shader->transposedKnown = true;
        for (int i = 0; i < shader->parse->symbol_count; ++i) {
            const MOJOSHADER_symbol& symbol = shader->parse->symbols[i];
            const int index = symbol.name ? paramByName(symbol.name) : -1;
            if (index >= 0 && d3dx_effect_desc::matrixNeedsTranspose(fx->params[index].value, symbol))
                shader->transposed.emplace_back(&symbol, index);
        }
    }
    for (const auto& [symbol, index] : shader->transposed)
        d3dx_effect_desc::writeMatrixColumns(fx->params[index].value, *symbol, registerFile, registerCount);
}

void EffectObject::uploadConstants() {
    transposeMatrixConstants(boundVertex, vsRegisters, kVertexRegisters);
    transposeMatrixConstants(boundPixel, psRegisters, kPixelRegisters);
    onDevice([&] {
        const uint32_t vertex = boundVertex ? boundVertex->floatRegisters : kVertexRegisters;
        const uint32_t pixel = boundPixel ? std::min(boundPixel->floatRegisters, kPixelRegisters) : kPixelRegisters;
        if (vertex) device->SetVertexShaderConstantF(0, vsRegisters, vertex);
        if (pixel) device->SetPixelShaderConstantF(0, psRegisters, pixel);
    });
}

// ----- effect creation ----------------------------------------------------------------------------------------
bool EffectObject::build(const uint8_t* data, uint32_t size) {
    MOJOSHADER_effectShaderContext ctx{};
    ctx.compileShader = cbCompileShader;
    ctx.shaderAddRef = cbShaderAddRef;
    ctx.deleteShader = cbDeleteShader;
    ctx.getParseData = cbGetParseData;
    ctx.bindShaders = cbBindShaders;
    ctx.getBoundShaders = cbGetBoundShaders;
    ctx.mapUniformBufferMemory = cbMapUniforms;
    ctx.unmapUniformBufferMemory = cbUnmapUniforms;
    ctx.getError = cbGetError;
    ctx.shaderContext = this;
    MOJOSHADER_effect* parsed = MOJOSHADER_compileEffect(data, size, nullptr, 0, nullptr, 0, &ctx);
    if (!parsed) return false;
    if (parsed->error_count > 0) {
        std::fprintf(stderr, "[d3dx] effect rejected by MojoShader: %s\n", parsed->errors[0].error);
        return false;
    }
    fx = parsed;
    fx->current_pass = -1;
    gameTechnique = fx->current_technique ? int(fx->current_technique - fx->techniques) : -1;
    textures.assign(fx->param_count, nullptr);
    for (int i = 0; i < fx->param_count; ++i) {
        parameterHandles.push_back(kHandleBase + 1 + uint32_t(handles.size()));
        handles.push_back({HandleKind::Parameter, uint32_t(i), 0});
    }
    passHandles.resize(fx->technique_count);
    for (int t = 0; t < fx->technique_count; ++t) {
        techniqueHandles.push_back(kHandleBase + 1 + uint32_t(handles.size()));
        handles.push_back({HandleKind::Technique, uint32_t(t), 0});
        for (uint32_t p = 0; p < fx->techniques[t].pass_count; ++p) {
            passHandles[t].push_back(kHandleBase + 1 + uint32_t(handles.size()));
            handles.push_back({HandleKind::Pass, uint32_t(t), p});
        }
    }
    stateParams.assign(size_t(fx->param_count), 0);
    for (int i = 0; i < fx->expression_count; ++i) {
        const MOJOSHADER_effectExpression& e = fx->expressions[i];
        stateExpressions[e.state] = &e;
        for (uint32_t j = 0; j < e.param_count; ++j)
            if (e.params[j] >= 0 && e.params[j] < fx->param_count) stateParams[size_t(e.params[j])] = 1;
    }
    // A sampler parameter's value holds the sampler states themselves.
    for (int i = 0; i < fx->param_count; ++i) {
        const auto type = fx->params[i].value.type.parameter_type;
        if (type >= MOJOSHADER_SYMTYPE_SAMPLER && type <= MOJOSHADER_SYMTYPE_SAMPLERCUBE) stateParams[size_t(i)] = 1;
    }
    // Annotation handles come after the others, so the parameter, technique and pass numbering does not change.
    for (int i = 0; i < fx->param_count; ++i)
        addAnnotations(parameterHandles[i], fx->params[i].annotations, fx->params[i].annotation_count);
    for (int t = 0; t < fx->technique_count; ++t) {
        MOJOSHADER_effectTechnique& technique = fx->techniques[t];
        addAnnotations(techniqueHandles[t], technique.annotations, technique.annotation_count);
        for (uint32_t p = 0; p < technique.pass_count; ++p)
            addAnnotations(passHandles[t][p], technique.passes[p].annotations, technique.passes[p].annotation_count);
    }
    std::fprintf(stderr, "[d3dx] effect built: %d parameters, %d techniques\n", fx->param_count, fx->technique_count);
    return true;
}

// ----- handle and name resolution ------------------------------------------------------------------------------
void EffectObject::addAnnotations(uint32_t owner, MOJOSHADER_effectAnnotation* values, uint32_t count) {
    if (!values || count == 0) return;
    AnnotationList& list = annotationLists[owner];
    list.values = values;
    list.count = count;
    for (uint32_t i = 0; i < count; ++i) {
        list.handles.push_back(kHandleBase + 1 + uint32_t(handles.size()));
        handles.push_back({HandleKind::Annotation, uint32_t(annotations.size()), 0});
        annotations.push_back(&values[i]);
    }
}

// The annotations of a parameter, technique or pass handle (null when it has none). A guest string is taken as a
// parameter name, then a technique name, as D3DX does for the object argument.
const AnnotationList* EffectObject::annotationsOf(uint32_t value) const {
    uint32_t owner = value;
    if (value && value <= kHandleBase) {
        int index = paramIndex(value);
        if (index >= 0) owner = parameterHandles[index];
        else if ((index = techniqueIndex(value)) >= 0) owner = techniqueHandles[index];
        else return nullptr;
    }
    auto found = annotationLists.find(owner);
    return found == annotationLists.end() ? nullptr : &found->second;
}

// The value a Get*/Set* call reads or writes: a parameter (by handle or name) or an annotation (by handle).
MOJOSHADER_effectValue* EffectObject::valueOf(uint32_t value) const {
    if (const Handle* annotation = handleOf(value, HandleKind::Annotation)) return annotations[annotation->a];
    int index = paramIndex(value);
    return index >= 0 ? &fx->params[index].value : nullptr;
}

int EffectObject::paramByName(const char* name) const {
    for (int i = 0; fx && i < fx->param_count; ++i)
        if (fx->params[i].value.name && std::strcmp(fx->params[i].value.name, name) == 0) return i;
    return -1;
}

// Diagnostics only (NFSMW_SHADOW_DIAG=1), never changes a draw: one line per distinct (effect, technique, shadowLevel,
// InvShadowStrength, ShadowMapScale) at Begin, at most 200 lines, then a table of Begin counts every 600 presents.
extern "C" uint32_t getD3D9PresentCount() __attribute__((weak));
static bool shadowDiagOn() {
    static const bool on = [] { const char* e = std::getenv("NFSMW_SHADOW_DIAG"); return e && e[0] && e[0] != 0; }();
    return on;
}
static float shadowDiagParam(const EffectObject& e, const char* name, bool* found) {
    const int i = e.paramByName(name);
    *found = i >= 0 && e.fx->params[i].value.values && e.fx->params[i].value.type.parameter_type == MOJOSHADER_SYMTYPE_FLOAT;
    return *found ? e.fx->params[i].value.valuesF[0] : 0.0f;
}
static void shadowDiagBegin(const EffectObject& e) {
    if (!shadowDiagOn() || !e.fx || !e.fx->current_technique) return;
    static std::mutex lock;
    struct Key { const void* fx; int tech; int level; uint32_t inv, scale; bool operator<(const Key& o) const {
        return std::tie(fx, tech, level, inv, scale) < std::tie(o.fx, o.tech, o.level, o.inv, o.scale); } };
    static std::map<Key, uint32_t> seen;
    static uint32_t lastTable = 0;
    const MOJOSHADER_effectTechnique* t = e.fx->current_technique;
    int level = -1;
    const int a = d3dx_effect_desc::annotationByName(t->annotations, t->annotation_count, "shadowLevel");
    if (a >= 0 && t->annotations[a].values) level = t->annotations[a].valuesI[0];
    bool hasInv = false, hasScale = false;
    const float inv = shadowDiagParam(e, "InvShadowStrength", &hasInv), scale = shadowDiagParam(e, "ShadowMapScale", &hasScale);
    Key k{e.fx, int(t - e.fx->techniques), level, 0, 0};
    std::memcpy(&k.inv, &inv, 4); std::memcpy(&k.scale, &scale, 4);
    if (!hasInv) k.inv = 0x7FC00001u;
    if (!hasScale) k.scale = 0x7FC00001u;
    const uint32_t frame = &getD3D9PresentCount ? getD3D9PresentCount() : 0;
    std::lock_guard<std::mutex> guard(lock);
    auto it = seen.find(k);
    if (it == seen.end()) {
        if (seen.size() >= 200) return;
        it = seen.emplace(k, 0).first;
        char iv[24] = "-", sc[24] = "-";
        if (hasInv) std::snprintf(iv, sizeof iv, "%.4f", inv);
        if (hasScale) std::snprintf(sc, sizeof sc, "%.4f", scale);
        std::printf("[SHADOWDIAG tech f=%u] fx=%p tech=%d %s shadowLevel=%d InvShadowStrength=%s ShadowMapScale=%s\n", frame,
                    static_cast<const void*>(e.fx), k.tech, t->name ? t->name : "?", level, iv, sc);
    }
    ++it->second;
    if (frame >= lastTable + 600) {
        lastTable = frame;
        std::printf("[SHADOWDIAG table f=%u] Begin counts per technique:\n", frame);
        int n = 0;
        for (const auto& kv : seen) {
            float i2, s2; std::memcpy(&i2, &kv.first.inv, 4); std::memcpy(&s2, &kv.first.scale, 4);
            const MOJOSHADER_effectTechnique* tt = nullptr;
            if (kv.first.fx == e.fx) tt = &e.fx->techniques[kv.first.tech];
            if (n++ < 40)
                std::printf("[SHADOWDIAG table]   fx=%p tech=%d%s%s shadowLevel=%d inv=%g scale=%g begins=%u\n", kv.first.fx, kv.first.tech,
                            tt ? " " : "", tt && tt->name ? tt->name : "", kv.first.level, double(i2), double(s2), kv.second);
        }
    }
    std::fflush(stdout);
}

// Diagnostics only (NFSMW_SHADOW_DIAG=1): the lighting constants the runtime holds for an effect, one line per effect object
// per 120 presents (the first Begin of the window), at most 16 effects per window and 600 lines in all. Reads only.
static void shadowDiagLight(const EffectObject& e) {
    if (!shadowDiagOn() || !e.fx || !e.fx->current_technique) return;
    static const char* const kNames[] = {"AmbientColour", "DiffuseColour", "SpecularColour", "SunColor", "LocalColourMatrix",
        "LocalDirectionMatrix", "ShadowColor", "InvShadowStrength", "ShadowMapScale", "FogValue", "Fog_Const_1", "Fog_Const_2",
        "Fog_Const_3", "CloudIntensity", "DiffuseMin", "DiffuseRange"};
    const uint32_t frame = &getD3D9PresentCount ? getD3D9PresentCount() : 0;
    const uint32_t window = frame / 120u;
    static std::mutex lock;
    static std::map<const void*, uint32_t> lastWindow;
    static uint32_t curWindow = ~0u, inWindow = 0, lines = 0;
    std::lock_guard<std::mutex> guard(lock);
    if (window != curWindow) { curWindow = window; inWindow = 0; }
    auto it = lastWindow.find(e.fx);
    if (it != lastWindow.end() && it->second == window) return;
    if (inWindow >= 16 || lines >= 600) return;
    lastWindow[e.fx] = window;
    ++inWindow; ++lines;
    char buf[1800];
    int n = std::snprintf(buf, sizeof buf, "[SHADOWDIAG light f=%u] fx=%p tech=%d %s", frame, static_cast<const void*>(e.fx),
                          int(e.fx->current_technique - e.fx->techniques), e.fx->current_technique->name ? e.fx->current_technique->name : "?");
    for (const char* name : kNames) {
        const int i = e.paramByName(name);
        if (i < 0) continue;
        const MOJOSHADER_effectValue& v = e.fx->params[i].value;
        if (!v.values || v.type.parameter_type != MOJOSHADER_SYMTYPE_FLOAT) continue;
        unsigned count = 1;
        if (v.type.parameter_class == MOJOSHADER_SYMCLASS_VECTOR) count = v.type.columns ? v.type.columns : 4;
        else if (v.type.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_ROWS || v.type.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_COLUMNS)
            count = v.type.rows * v.type.columns;
        count = std::min(count, std::min(16u, unsigned(v.value_count)));
        if (n < int(sizeof buf) - 140) {
            n += std::snprintf(buf + n, sizeof buf - n, " %s=", name);
            for (unsigned k = 0; k < count && n < int(sizeof buf) - 40; ++k)
                n += std::snprintf(buf + n, sizeof buf - n, k ? ",%.3f" : "%.3f", double(v.valuesF[k]));
        }
    }
    std::printf("%s\n", buf);
    std::fflush(stdout);
}

// A parameter handle, or the guest string of a parameter name (D3DX accepts both).
int EffectObject::paramIndex(uint32_t value) const {
    if (!value || !fx) return -1;
    if (value > kHandleBase) {
        uint32_t index = value - kHandleBase - 1;
        if (index < handles.size())
            return handles[index].kind == HandleKind::Parameter ? int(handles[index].a) : -1;
        return -1;
    }
    const char* name = static_cast<const char*>(d3dGuestPointer(value));
    return name ? paramByName(name) : -1;
}

uint32_t EffectObject::techniqueCount() const { return fx ? uint32_t(fx->technique_count) : 0; }

int EffectObject::techniqueIndex(uint32_t value) const {
    if (!value || !fx) return -1;
    if (value > kHandleBase) {
        uint32_t index = value - kHandleBase - 1;
        if (index < handles.size()) return handles[index].kind == HandleKind::Technique ? int(handles[index].a) : -1;
        return -1;
    }
    const char* name = static_cast<const char*>(d3dGuestPointer(value));
    if (!name) return -1;
    for (int t = 0; t < fx->technique_count; ++t)
        if (fx->techniques[t].name && std::strcmp(fx->techniques[t].name, name) == 0) return t;
    return -1;
}

// ----- parameter values -----------------------------------------------------------------------------------------
void poolShare(PoolObject* pool, EffectObject* from, int index, const void* data, uint32_t offset, uint32_t bytes);

// Bytes the parameter can hold (MojoShader sizes parameter values as value_count dwords).
uint32_t setRawImpl(EffectObject* e, uint32_t value, const void* data, uint32_t offset, uint32_t bytes) {
    int index = e->paramIndex(value);
    if (index < 0 || !data) return kInvalidCall;
    MOJOSHADER_effectParam& param = e->fx->params[index];
    uint32_t capacity = uint32_t(param.value.value_count) * 4u;
    if (offset >= capacity) return kOK;
    if (bytes > capacity - offset) {
        if (!e->warnedRawClamp) {
            e->warnedRawClamp = true;
            std::fprintf(stderr, "[d3dx] SetRaw/SetValue larger than parameter '%s' (%u bytes): clamped\n",
                         param.value.name ? param.value.name : "?", capacity);
        }
        bytes = capacity - offset;
    }
    e->writeParam(index, data, offset, bytes);
    if (e->pool && e->sharedValue(index)) poolShare(e->pool, e, index, data, offset, bytes);
    return kOK;
}

uint32_t EffectObject::setRaw(uint32_t value, const void* data, uint32_t offset, uint32_t bytes) {
    return setRawImpl(this, value, data, offset, bytes);
}

uint32_t EffectObject::getRaw(uint32_t value, void* data, uint32_t offset, uint32_t bytes) {
    const MOJOSHADER_effectValue* v = valueOf(value);  // parameters and annotations (MW reads technique annotations)
    if (!v || !data) return kInvalidCall;
    uint32_t capacity = uint32_t(v->value_count) * 4u;
    if (offset >= capacity) return kOK;
    if (bytes > capacity - offset) bytes = capacity - offset;
    std::memcpy(data, static_cast<const char*>(v->values) + offset, bytes);
    return kOK;
}

// Scalar arrays (SetBoolArray / SetIntArray / SetFloatArray) come packed, one dword per element. D3DX keeps each
// element in its own 16-byte slot (value_count is 4 per element), and MojoShader reads them that way when it fills
// a preshader or a constant register (copy_parameter_data: element j at dword 4j). Writing the packed dwords
// as they are put element j at dword j, so the blend states read by BlendState[j] came out wrong (the flare boxes).
uint32_t EffectObject::setScalarArray(uint32_t value, const void* packed, uint32_t count) {
    const int index = paramIndex(value);
    if (index < 0 || !packed) return kInvalidCall;
    const MOJOSHADER_effectValue& v = fx->params[index].value;
    if (v.type.parameter_class != MOJOSHADER_SYMCLASS_SCALAR || count == 0 || v.value_count < 4u * count)
        return setRaw(value, packed, 0, count * 4u);
    std::vector<uint32_t> slots(size_t(count) * 4u, 0u);
    d3dx_effect_desc::packedScalarsToSlots(packed, count, slots.data());
    return setRaw(value, slots.data(), 0, count * 16u);
}

uint32_t EffectObject::getScalarArray(uint32_t value, void* packed, uint32_t count) {
    const int index = paramIndex(value);
    if (index < 0 || !packed) return kInvalidCall;
    const MOJOSHADER_effectValue& v = fx->params[index].value;
    if (v.type.parameter_class != MOJOSHADER_SYMCLASS_SCALAR || count == 0 || v.value_count < 4u * count || !v.values)
        return getRaw(value, packed, 0, count * 4u);
    const char* slots = static_cast<const char*>(v.values);
    char* dst = static_cast<char*>(packed);
    for (uint32_t i = 0; i < count; ++i) std::memcpy(dst + size_t(i) * 4u, slots + size_t(i) * 16u, 4);
    return kOK;
}

// Guest address of a name owned by the MojoShader effect. The copy is made on first use and freed with the effect.
uint32_t EffectObject::guestStringFor(const char* text) {
    auto found = guestStrings.find(text);
    if (found != guestStrings.end()) return found->second;
    uint32_t address = d3dGuestCopyString(text);
    guestStrings[text] = address;
    return address;
}

// The handle's entry when the handle is one of this effect's handles of the given kind (null otherwise).
const Handle* EffectObject::handleOf(uint32_t value, HandleKind kind) const {
    if (value <= kHandleBase) return nullptr;
    uint32_t index = value - kHandleBase - 1;
    if (index >= handles.size() || handles[index].kind != kind) return nullptr;
    return &handles[index];
}

// ----- pass state ---------------------------------------------------------------------------------------------
// The DWORD a state is set to: its literal value, or its expression evaluated with the current parameter values
// (MW: ColorWriteEnable = FEColorWriteFlag, SrcBlend = BlendState[1], CullMode = Cull_Mode, MinFilter =
// BaseMinTextureFilter). False when the state has no value to set.
bool EffectObject::stateValue(const MOJOSHADER_effectValue& value, uint32_t& out) {
    auto found = stateExpressions.find(&value);
    if (found == stateExpressions.end()) {
        if (!value.valuesI) return false;
        out = uint32_t(value.valuesI[0]);
        return true;
    }
    ExprCache& cache = exprCache[&value];
    float result[4];
    if (cache.valid && !exprStale(found->second, cache.stamp)) {
        std::memcpy(result, cache.result, sizeof result);  // no parameter it reads was written since
    } else {
        if (!MOJOSHADER_effectEvaluateExpression(fx, found->second, result)) {
            cache.valid = false;
            if (!warnedExpression) {
                warnedExpression = true;
                std::fprintf(stderr, "[d3dx] effect state expression names an unknown parameter: state not set\n");
            }
            return false;
        }
        std::memcpy(cache.result, result, sizeof result);
        cache.stamp = g_fxStamp;
        cache.valid = true;
    }
    if (value.type.parameter_type == MOJOSHADER_SYMTYPE_FLOAT) std::memcpy(&out, &result[0], 4);
    else out = uint32_t(int32_t(std::lrint(result[0])));  // bool and int states: the expression computes a float
    return true;
}

static bool samePassArrays(const MOJOSHADER_effectStateChanges& a, const MOJOSHADER_effectStateChanges& b) {
    return a.render_state_changes == b.render_state_changes && a.render_state_change_count == b.render_state_change_count &&
           a.sampler_state_changes == b.sampler_state_changes && a.sampler_state_change_count == b.sampler_state_change_count &&
           a.vertex_sampler_state_changes == b.vertex_sampler_state_changes &&
           a.vertex_sampler_state_change_count == b.vertex_sampler_state_change_count;
}

// NFSMW_FX_STATE_CHECK=1 (tests): evaluate the states again at every reuse and report any difference.
static void checkPassOps(const std::vector<DeviceOp>& used, const std::vector<DeviceOp>& fresh) {
    static uint64_t checked = 0, wrong = 0;
    bool same = used.size() == fresh.size();
    for (size_t i = 0; same && i < used.size(); ++i)
        same = used[i].kind == fresh[i].kind && used[i].stage == fresh[i].stage && used[i].type == fresh[i].type &&
               used[i].value == fresh[i].value && used[i].texture == fresh[i].texture;
    ++checked;
    if (!same && ++wrong <= 20) std::fprintf(stderr, "[d3dx] STATE CHECK: a reused pass state list is WRONG (%zu states)\n", used.size());
    if (checked % 20000 == 0)
        std::fprintf(stderr, "[d3dx] STATE CHECK: %llu reused lists checked, %llu wrong\n", (unsigned long long)checked, (unsigned long long)wrong);
}

void EffectObject::applyPassStates() {
    static const bool check = [] { const char* e = std::getenv("NFSMW_FX_STATE_CHECK"); return e && e[0] == '1'; }();
    PassList* list = nullptr;
    if (passListLast < passLists.size() && samePassArrays(passLists[passListLast].key, changes)) list = &passLists[passListLast];
    for (size_t i = 0; !list && i < passLists.size(); ++i)
        if (samePassArrays(passLists[i].key, changes)) list = &passLists[i];
    if (list && list->epoch == stateEpoch) {
        for (DeviceOp& op : list->ops)
            if (op.kind == kOpTexture) op.texture = op.value ? textures[op.value - 1] : nullptr;
        if (check) {
            std::vector<DeviceOp> fresh;
            exprCache.clear();
            buildPassOps(fresh);
            checkPassOps(list->ops, fresh);
        }
    } else {
        if (!list) {
            if (passLists.size() < kMaxPassLists) {
                passLists.emplace_back();
                list = &passLists.back();
            } else {
                list = &passLists[passListNext++ % kMaxPassLists];
            }
            list->key = changes;
        }
        buildPassOps(list->ops);
        list->epoch = stateEpoch;
    }
    passListLast = size_t(list - passLists.data());
    runDeviceOps(device, list->ops);
}

void EffectObject::buildPassOps(std::vector<DeviceOp>& ops) {
    ops.clear();
    ops.reserve(changes.render_state_change_count + changes.sampler_state_change_count + changes.vertex_sampler_state_change_count);
    for (uint32_t i = 0; i < changes.render_state_change_count; ++i) {
        const MOJOSHADER_effectState& state = changes.render_state_changes[i];
        uint32_t d3d = 0, v = 0;
        if (d3dx_effect_desc::isPassStageState(int(state.type))) {  // Texture[n] and sampler states of a stage
            const uint32_t stage = state.index;
            if (int(state.type) == d3dx_effect_desc::kPassStateTexture) {
                int param = state.value.valuesI ? d3dx_effect_desc::textureParamForObject(fx, state.value.valuesI[0]) : -1;
                ops.push_back({kOpTexture, stage, 0, uint32_t(param + 1), param >= 0 ? textures[param] : nullptr});
            } else if (mapState(kSamplerStates, sizeof kSamplerStates / sizeof kSamplerStates[0],
                                uint32_t(state.type) - d3dx_effect_desc::kPassStateSamplerBase, d3d) &&
                       stateValue(state.value, v)) {
                ops.push_back({kOpSamplerState, stage, d3d, v, nullptr});
            }
            continue;
        }
        if (!mapState(kRenderStates, sizeof kRenderStates / sizeof kRenderStates[0], state.type, d3d)) continue;  // shader slots
        if (stateValue(state.value, v)) ops.push_back({kOpRenderState, 0, d3d, v, nullptr});
    }
    collectSamplerStates(ops);
}

void EffectObject::collectSamplerStates(std::vector<DeviceOp>& ops) {
    auto collect = [&](const MOJOSHADER_samplerStateRegister& sampler, uint32_t stage) {
        int param = d3dx_effect_desc::textureParamForSampler(fx, sampler);  // the texture the effect data names for it
        ops.push_back({kOpTexture, stage, 0, uint32_t(param + 1), param >= 0 ? textures[param] : nullptr});
        for (uint32_t s = 0; s < sampler.sampler_state_count; ++s) {
            const MOJOSHADER_effectSamplerState& state = sampler.sampler_states[s];
            uint32_t d3d = 0, v = 0;
            if (!mapState(kSamplerStates, sizeof kSamplerStates / sizeof kSamplerStates[0], state.type, d3d)) continue;
            if (stateValue(state.value, v)) ops.push_back({kOpSamplerState, stage, d3d, v, nullptr});
        }
    };
    for (uint32_t i = 0; i < changes.sampler_state_change_count; ++i)
        collect(changes.sampler_state_changes[i], changes.sampler_state_changes[i].sampler_register);
    for (uint32_t i = 0; i < changes.vertex_sampler_state_change_count; ++i)
        collect(changes.vertex_sampler_state_changes[i], kVertexTextureStage + changes.vertex_sampler_state_changes[i].sampler_register);
}

void EffectObject::applySamplerStates() {
    std::vector<DeviceOp> ops;
    collectSamplerStates(ops);
    runDeviceOps(device, ops);
}

// ----- guest method table (ID3DXEffect vtable order, d3dx9effect.h) -------------------------------------------------
uint32_t putU32(uint32_t address, uint32_t value) {
    if (void* p = d3dGuestPointer(address)) std::memcpy(p, &value, 4);
    return kOK;
}

void transpose(const float* src, float* dst) {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) dst[c * 4 + r] = src[r * 4 + c];
}

uint32_t EffectObject::dispatch(uint32_t method, const uint32_t* args, uint32_t* argumentCount) {
    auto arg = [&](uint32_t i) { return args[i]; };
    auto guest = [](uint32_t address) { return d3dGuestPointer(address); };
    // Arguments include `this` (args[0]); argumentCount is the stdcall argument count the bridge pops.
    switch (method) {
    case 3:  // GetDesc(D3DXEFFECT_DESC*): Creator, Parameters, Techniques, Functions
        *argumentCount = 2;
        if (void* out = guest(arg(1))) {
            uint32_t desc[4] = {0, uint32_t(fx ? fx->param_count : 0), techniqueCount(), 0};
            std::memcpy(out, desc, sizeof desc);
        }
        return kOK;
    case 8:  // GetParameter(hContainer, index)
        *argumentCount = 3;
        if (arg(1) != 0 || !fx || arg(2) >= uint32_t(fx->param_count)) return 0;
        return parameterHandles[arg(2)];
    case 9:  // GetParameterByName(hContainer, name)
        *argumentCount = 3;
        if (arg(1) != 0) return 0;
        {
            int index = paramIndex(arg(2));
            return index >= 0 ? parameterHandles[index] : 0;
        }
    case 12:  // GetTechnique(index)
        *argumentCount = 2;
        return fx && arg(1) < techniqueCount() ? techniqueHandles[arg(1)] : 0;
    case 13: {  // GetTechniqueByName(name)
        *argumentCount = 2;
        int t = techniqueIndex(arg(1));
        return t >= 0 ? techniqueHandles[t] : 0;
    }
    case 14: {  // GetPass(hTechnique, index)
        *argumentCount = 3;
        int t = techniqueIndex(arg(1));
        if (t < 0 || arg(2) >= passHandles[t].size()) return 0;
        return passHandles[t][arg(2)];
    }
    case 18: {  // GetAnnotation(hObject, index)
        *argumentCount = 3;
        const AnnotationList* list = annotationsOf(arg(1));
        return list && arg(2) < list->count ? list->handles[arg(2)] : 0;
    }
    case 19: {  // GetAnnotationByName(hObject, name)
        *argumentCount = 3;
        const AnnotationList* list = annotationsOf(arg(1));
        if (!list) return 0;
        int index = d3dx_effect_desc::annotationByName(list->values, list->count,
                                                       static_cast<const char*>(guest(arg(2))));
        return index >= 0 ? list->handles[index] : 0;
    }
    case 10:  // GetParameterBySemantic: MojoShader keeps no semantic table for the effect
    case 11:  // GetParameterElement
    case 16:  // GetFunction
    case 17:  // GetFunctionByName
        *argumentCount = method == 16 || method == 17 ? 2 : 3;
        logFirstCall(method, "returns no handle (not used by the MW effects)");
        return 0;
    case 15: {  // GetPassByName(hTechnique, name)
        *argumentCount = 3;
        int t = techniqueIndex(arg(1));
        if (t < 0 || !fx) return 0;
        const char* name = static_cast<const char*>(guest(arg(2)));
        for (uint32_t p = 0; name && p < fx->techniques[t].pass_count; ++p)
            if (fx->techniques[t].passes[p].name && std::strcmp(fx->techniques[t].passes[p].name, name) == 0)
                return passHandles[t][p];
        return 0;
    }
    case 4: {  // GetParameterDesc(hParameter, D3DXPARAMETER_DESC*)
        *argumentCount = 3;
        int index = paramIndex(arg(1));
        void* out = guest(arg(2));
        if (index < 0 || !out) return kInvalidCall;
        d3dx_effect_desc::GuestString strings = [this](const char* text) { return guestStringFor(text); };
        uint32_t desc[d3dx_effect_desc::kParameterDwords];
        d3dx_effect_desc::fillParameter(fx->params[index], strings, desc);
        std::memcpy(out, desc, sizeof desc);
        return kOK;
    }
    case 5: {  // GetTechniqueDesc(hTechnique, D3DXTECHNIQUE_DESC*)
        *argumentCount = 3;
        int t = techniqueIndex(arg(1));
        void* out = guest(arg(2));
        if (t < 0 || !out) return kInvalidCall;
        d3dx_effect_desc::GuestString strings = [this](const char* text) { return guestStringFor(text); };
        uint32_t desc[d3dx_effect_desc::kTechniqueDwords];
        d3dx_effect_desc::fillTechnique(fx->techniques[t], strings, desc);
        std::memcpy(out, desc, sizeof desc);
        return kOK;
    }
    case 6: {  // GetPassDesc(hPass, D3DXPASS_DESC*)
        *argumentCount = 3;
        const Handle* pass = handleOf(arg(1), HandleKind::Pass);
        void* out = guest(arg(2));
        if (!pass || !out) return kInvalidCall;
        d3dx_effect_desc::GuestString strings = [this](const char* text) { return guestStringFor(text); };
        uint32_t desc[d3dx_effect_desc::kPassDwords];
        d3dx_effect_desc::fillPass(fx->techniques[pass->a].passes[pass->b], strings, desc);
        std::memcpy(out, desc, sizeof desc);
        return kOK;
    }
    case 7:  // GetFunctionDesc: GetFunction never returns a handle, so this is not reachable
        *argumentCount = 3;
        logFirstCall(method, "not implemented: E_NOTIMPL");
        return kNotImpl;
    case 20:  // SetValue(h, data, bytes)
        *argumentCount = 4;
        return setFromData(method, args, guest(arg(2)));
    case 21:  // GetValue(h, data, bytes)
        *argumentCount = 4;
        return getRaw(arg(1), guest(arg(2)), 0, arg(3));
    case 22: case 26: case 30:  // SetBool / SetInt / SetFloat: one dword
        *argumentCount = 3;
        return setFromData(method, args, nullptr);
    case 23: case 27: case 31:  // GetBool / GetInt / GetFloat
        *argumentCount = 3;
        return getRaw(arg(1), guest(arg(2)), 0, 4);
    case 24: case 28: case 32:  // SetBoolArray / SetIntArray / SetFloatArray: packed dwords, stored in 16-byte slots
        *argumentCount = 4;
        return setFromData(method, args, guest(arg(2)));
    case 25: case 29: case 33:  // Get*Array: the packed dwords back out of the slots
        *argumentCount = 4;
        return getScalarArray(arg(1), guest(arg(2)), arg(3));
    case 34: case 38:  // SetVector / SetMatrix
        *argumentCount = 3;
        return setFromData(method, args, guest(arg(2)));
    case 35: case 39:  // GetVector / GetMatrix
        *argumentCount = 3;
        return getRaw(arg(1), guest(arg(2)), 0, method == 35 ? 16u : 64u);
    case 36: case 40:  // SetVectorArray / SetMatrixArray
        *argumentCount = 4;
        return setFromData(method, args, guest(arg(2)));
    case 37: case 41:  // GetVectorArray / GetMatrixArray
        *argumentCount = 4;
        return getRaw(arg(1), guest(arg(2)), 0, arg(3) * (method == 37 ? 16u : 64u));
    case 44:  // SetMatrixTranspose(h, matrix)
        *argumentCount = 3;
        return setFromData(method, args, guest(arg(2)));
    case 46:  // SetMatrixTransposeArray(h, matrices, count)
        *argumentCount = 4;
        return setFromData(method, args, guest(arg(2)));
    case 42: {  // SetMatrixPointerArray(h, const D3DXMATRIX* const*, count)
        *argumentCount = 4;
        const uint32_t* pointers = static_cast<const uint32_t*>(guest(arg(2)));
        uint32_t count = arg(3);
        if (!pointers || count == 0 || count > 256) return kInvalidCall;
        std::vector<float> packed(count * 16);
        for (uint32_t i = 0; i < count; ++i) {
            const float* matrix = static_cast<const float*>(guest(pointers[i]));
            if (!matrix) return kInvalidCall;
            std::memcpy(packed.data() + i * 16, matrix, 64);
        }
        return setRaw(arg(1), packed.data(), 0, count * 64u);
    }
    case 45:  // GetMatrixTranspose: not used by MW, the matrix stays as stored
        *argumentCount = 3;
        logFirstCall(method, "not implemented: E_NOTIMPL");
        return kNotImpl;
    case 43:  // GetMatrixPointerArray / GetMatrixTransposeArray / GetMatrixTransposePointerArray
    case 47:
    case 48:
    case 49:
        *argumentCount = 4;
        logFirstCall(method, "not implemented: E_NOTIMPL");
        return kNotImpl;
    case 50:  // SetString: MW's effects have no string parameters
        *argumentCount = 3;
        logFirstCall(method, "string parameters are not stored: S_OK");
        return kOK;
    case 51:  // GetString
        *argumentCount = 3;
        return kNotImpl;
    case 52: {  // SetTexture(h, texture)
        *argumentCount = 3;
        int index = paramIndex(arg(1));
        if (index < 0) return kInvalidCall;
        setTextureObject(index, d3dGuestNative(arg(2)));
        return kOK;
    }
    case 53:  // GetTexture
        *argumentCount = 3;
        return putU32(arg(2), 0);
    case 54: case 55:  // GetPixelShader / GetVertexShader
        *argumentCount = 3;
        return putU32(arg(2), 0);
    case 56:  // SetArrayRange(h, start, end): arrays are stored whole
        *argumentCount = 4;
        return kOK;
    case 57:  // GetPool
        *argumentCount = 2;
        return putU32(arg(1), 0);
    case 58: {  // SetTechnique(h)
        *argumentCount = 2;
        int t = techniqueIndex(arg(1));
        if (t < 0) return kInvalidCall;
        MOJOSHADER_effectSetTechnique(fx, &fx->techniques[t]);
        gameTechnique = t;
        return kOK;
    }
    case 59:  // GetCurrentTechnique
        *argumentCount = 1;
        if (!fx || !fx->current_technique) return 0;
        return techniqueHandles[fx->current_technique - fx->techniques];
    case 60:  // ValidateTechnique
        *argumentCount = 2;
        return kOK;
    case 61: {  // FindNextValidTechnique(hPrev, hNext*): every technique is valid on the host device
        *argumentCount = 3;
        int start = arg(1) ? techniqueIndex(arg(1)) + 1 : 0;
        if (fx && start < fx->technique_count) return putU32(arg(2), techniqueHandles[start]);
        putU32(arg(2), 0);
        return kFalse;
    }
    case 62:  // IsParameterUsed
        *argumentCount = 3;
        return 1;
    case 63: {  // Begin(UINT* passes, DWORD flags)
        *argumentCount = 3;
        if (!fx || !fx->current_technique) return kFail;
        unsigned int passes = 0;
        uint32_t flags = arg(2);
        MOJOSHADER_effectBegin(fx, &passes, (flags & 2u) ? 0 : 1, &changes);
        shadowDiagBegin(*this);
        shadowDiagLight(*this);
        if (arg(1)) putU32(arg(1), passes);
        return kOK;
    }
    case 64: {  // BeginPass(pass)
        *argumentCount = 2;
        if (!fx || !fx->current_technique || arg(1) >= fx->current_technique->pass_count) return kInvalidCall;
        MOJOSHADER_effectBeginPass(fx, arg(1));
        applyPassStates();
        return kOK;
    }
    case 65:  // CommitChanges: constants are uploaded in unmapUniformBufferMemory, states, textures and samplers here
        *argumentCount = 1;
        if (!fx) return kInvalidCall;
        MOJOSHADER_effectCommitChanges(fx);
        // Inside a pass the states computed from parameters follow the new values (D3DX re-applies them too).
        if (fx->current_pass >= 0) applyPassStates();
        else applySamplerStates();
        return kOK;
    case 66:  // EndPass
        *argumentCount = 1;
        if (fx) MOJOSHADER_effectEndPass(fx);
        return kOK;
    case 67:  // End
        *argumentCount = 1;
        if (fx) MOJOSHADER_effectEnd(fx);
        return kOK;
    case 68:  // GetDevice(IDirect3DDevice9**)
        *argumentCount = 2;
        return putU32(arg(1), d3dGuestWrap(device, kKindDevice));
    case 69: case 70:  // OnLostDevice / OnResetDevice: the device keeps its resources
        *argumentCount = 1;
        return kOK;
    case 71: case 72:  // SetStateManager / GetStateManager: the bridge owns the device state
        *argumentCount = 2;
        return method == 72 ? putU32(arg(1), 0) : kOK;
    case 73: case 74: case 75: case 76: case 77:  // parameter blocks and CloneEffect (not used by MW)
        *argumentCount = method == 73 || method == 74 ? 1 : (method == 75 || method == 76 ? 2 : 3);
        logFirstCall(method, "not implemented");
        if (method == 74) return 0;     // EndParameterBlock returns no block
        if (method == 76) return kOK;   // DeleteParameterBlock: nothing was recorded
        return kNotImpl;
    case 78:  // SetRawValue(h, data, offset, bytes)
        *argumentCount = 5;
        return setRaw(arg(1), guest(arg(2)), arg(3), arg(4));
    default:
        *argumentCount = 1;
        logFirstCall(method, "out of range: E_NOTIMPL");
        return kNotImpl;
    }
}

// The parameter setters, with the bytes the call reads already in host memory (`data`: the guest pointer when run
// from dispatch, the copy made when the call was queued). Same results as D3DX for the calls MW makes.
uint32_t EffectObject::setFromData(uint32_t method, const uint32_t* args, const void* data) {
    switch (method) {
    case 20: return setRaw(args[1], data, 0, args[3]);                    // SetValue
    case 22: case 26: case 30: {                                          // SetBool / SetInt / SetFloat
        uint32_t bits = args[2];
        return setRaw(args[1], &bits, 0, 4);
    }
    case 24: case 28: case 32: return setScalarArray(args[1], data, args[3]);
    case 34: case 38: return setRaw(args[1], data, 0, method == 34 ? 16u : 64u);
    case 36: case 40: return setRaw(args[1], data, 0, args[3] * (method == 36 ? 16u : 64u));
    case 44: {                                                            // SetMatrixTranspose
        const float* src = static_cast<const float*>(data);
        if (!src) return kInvalidCall;
        float dst[16];
        transpose(src, dst);
        return setRaw(args[1], dst, 0, 64);
    }
    case 46: {                                                            // SetMatrixTransposeArray
        const float* src = static_cast<const float*>(data);
        uint32_t count = args[3];
        if (!src || count == 0 || count > 256) return kInvalidCall;
        std::vector<float> dst(count * 16);
        for (uint32_t i = 0; i < count; ++i) transpose(src + i * 16, dst.data() + i * 16);
        return setRaw(args[1], dst.data(), 0, count * 64u);
    }
    case 78: return setRaw(args[1], data, args[3], args[4]);              // SetRawValue
    default: return kInvalidCall;
    }
}

void EffectObject::setTextureObject(int index, IUnknown* texture) {
    if (texture) texture->AddRef();
    if (textures[index]) textures[index]->Release();
    textures[index] = texture;
}

// Game thread: can the call be queued (d3dx_effect_desc::effectDeferredCall), and what does it return? Reads only what
// build() fixed (handles, parameter, technique and pass tables) and gameTechnique, never the values the render thread
// changes. false: the call takes the synchronous path, which also gives every failing HRESULT.
bool EffectObject::prepareDeferred(uint32_t method, const uint32_t* args, uint32_t* argumentCount, uint32_t* result,
                                   uint32_t* dataArg, uint32_t* dataBytes, bool* changesDeviceState, bool* answered) {
    const d3dx_effect_desc::EffectDeferredCall call = d3dx_effect_desc::effectDeferredCall(method, args);
    if (call.kind == d3dx_effect_desc::EffectDeferral::Sync || !fx) return false;
    *answered = false;
    switch (method) {
    case 58: {  // SetTechnique
        const int t = techniqueIndex(args[1]);
        if (t < 0) return false;
        gameTechnique = t;
        break;
    }
    case 63:  // Begin: the pass count of the current technique, written now (the guest reads it on return)
        if (gameTechnique < 0) return false;
        if (args[1]) putU32(args[1], fx->techniques[gameTechnique].pass_count);
        break;
    case 64:  // BeginPass
        if (gameTechnique < 0 || args[1] >= fx->techniques[gameTechnique].pass_count) return false;
        break;
    case 65: case 66: case 67:
        break;
    case 8: case 12: case 14:  // handle lookups: the same tables dispatch reads, fixed since build()
        *result = dispatch(method, args, argumentCount);
        *answered = true;
        return true;
    case 59:  // the technique the game selected last (what the render thread has once the queue drains)
        *argumentCount = 1;
        *result = gameTechnique >= 0 ? techniqueHandles[gameTechnique] : 0;
        *answered = true;
        return true;
    default:  // the setters: a parameter handle of this effect (annotation and technique handles fail: synchronous)
        if (paramIndex(args[1]) < 0) return false;
        break;
    }
    *argumentCount = call.argumentCount;
    *result = kOK;
    *dataArg = call.dataArg;
    *dataBytes = call.dataBytes;
    *changesDeviceState = call.changesDeviceState;
    return true;
}

// Render thread: a call prepareDeferred accepted, in queue order. `data` is the copy of args[dataArg]'s bytes,
// `texture` the native object SetTexture named (resolved when queued).
void EffectObject::runDeferred(uint32_t method, const uint32_t* args, const void* data, IUnknown* texture) {
    uint32_t count = 0;
    switch (method) {
    case 52: {
        const int index = paramIndex(args[1]);
        if (index >= 0) setTextureObject(index, texture);
        return;
    }
    case 58: {  // not dispatch: gameTechnique belongs to the game thread
        const int t = techniqueIndex(args[1]);
        if (t >= 0) MOJOSHADER_effectSetTechnique(fx, &fx->techniques[t]);
        return;
    }
    case 63: {  // the pass count was written when the call was queued
        const uint32_t begin[3] = {args[0], 0, args[2]};
        dispatch(63, begin, &count);
        return;
    }
    case 64: case 65: case 66: case 67:
        dispatch(method, args, &count);
        return;
    default:
        setFromData(method, args, data);
        return;
    }
}

// Pool: ID3DXEffectPool has no methods of its own (IUnknown only). MW creates one pool and passes it to
// D3DXCreateEffectFromResourceA for every effect. Parameters declared `shared` in the effects (flag
// D3DX_PARAMETER_SHARED: Cull_Mode, BlendState, ColorWriteMode, the light and fog colours) are then one value for all
// effects of the pool: the game sets ColorWriteMode on the world effect only and the car effect reads it.
class PoolObject final : public IUnknown {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
        if (out) *out = nullptr;
        return kNoInterface;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override;
    ULONG refs = 1;
    std::vector<EffectObject*> members;
    uint32_t generation = 0;  // bumped when an effect joins or leaves
};

std::mutex& poolsMutex() { static std::mutex m; return m; }
std::set<PoolObject*>& livePools() { static std::set<PoolObject*> s; return s; }

ULONG PoolObject::Release() {
    ULONG left = --refs;
    if (!left) {
        {
            std::lock_guard<std::mutex> lock(poolsMutex());
            livePools().erase(this);
        }
        delete this;
    }
    return left;
}

// The same shared parameter (name, type, class and size) in another effect of the pool, or -1.
int sharedTwin(const EffectObject* from, int index, const EffectObject* other) {
    const MOJOSHADER_effectValue& v = from->fx->params[index].value;
    if (!v.name) return -1;
    const int j = other->paramByName(v.name);
    if (!other->sharedValue(j)) return -1;
    const MOJOSHADER_effectValue& w = other->fx->params[j].value;
    if (w.type.parameter_type != v.type.parameter_type || w.type.parameter_class != v.type.parameter_class || w.value_count != v.value_count) return -1;
    return j;
}

void poolShare(PoolObject* pool, EffectObject* from, int index, const void* data, uint32_t offset, uint32_t bytes) {
    if (from->twinsGeneration != pool->generation) {
        from->twins.assign(size_t(from->fx->param_count), {});
        for (int i = 0; i < from->fx->param_count; ++i) {
            if (!from->sharedValue(i)) continue;
            for (EffectObject* other : pool->members) {
                if (other == from) continue;
                const int j = sharedTwin(from, i, other);
                if (j >= 0) from->twins[size_t(i)].push_back({other, j});
            }
        }
        from->twinsGeneration = pool->generation;
    }
    for (const auto& twin : from->twins[size_t(index)]) {
        twin.first->writeParam(twin.second, data, offset, bytes);
    }
}

// A new member takes the pool's current values for its shared parameters (D3DX: the first effect's values stay).
void poolJoin(PoolObject* pool, EffectObject* effect) {
    pool->AddRef();
    effect->pool = pool;
    for (int i = 0; i < effect->fx->param_count; ++i) {
        if (!effect->sharedValue(i)) continue;
        for (EffectObject* other : pool->members) {
            const int j = sharedTwin(effect, i, other);
            if (j < 0) continue;
            const MOJOSHADER_effectValue& w = other->fx->params[j].value;
            effect->writeParam(i, w.values, 0, w.value_count * 4u);
            break;
        }
    }
    pool->members.push_back(effect);
    ++pool->generation;
}

void poolLeave(PoolObject* pool, EffectObject* effect) {
    auto& m = pool->members;
    m.erase(std::remove(m.begin(), m.end(), effect), m.end());
    ++pool->generation;
    effect->pool = nullptr;
    pool->Release();
}

}  // namespace

long d3dxCreateEffectNative(void* deviceP, const uint8_t* data, uint32_t size, void* poolP, void** out) {
    if (out) *out = nullptr;
    if (!deviceP || !data || size < 8) return static_cast<long>(kInvalidCall);
    auto* effect = new EffectObject(static_cast<IDirect3DDevice9*>(deviceP));
    if (!effect->build(data, size)) {
        // A failed parse may leave MojoShader's own objects; the effect shell is released without touching them.
        effect->fx = nullptr;
        effect->Release();
        return static_cast<long>(kFail);
    }
    effect->paramFlags = d3dx_effect_desc::parameterFlags(data, size);
    if (effect->paramFlags.size() != size_t(effect->fx->param_count)) effect->paramFlags.clear();
    if (poolP) {
        auto* pool = static_cast<PoolObject*>(static_cast<IUnknown*>(poolP));
        std::lock_guard<std::mutex> lock(poolsMutex());
        if (livePools().count(pool)) poolJoin(pool, effect);
    }
    if (out) *out = effect;
    return 0;
}

void* d3dxCreateEffectPoolNative() {
    auto* pool = new PoolObject;
    std::lock_guard<std::mutex> lock(poolsMutex());
    livePools().insert(pool);
    return static_cast<IUnknown*>(pool);
}

uint32_t d3dxEffectDispatch(void* effect, uint32_t method, const uint32_t* args, uint32_t* argumentCount) {
    return static_cast<EffectObject*>(effect)->dispatch(method, args, argumentCount);
}

bool d3dxEffectPrepareDeferred(void* effect, uint32_t method, const uint32_t* args, uint32_t* argumentCount,
                               uint32_t* result, uint32_t* dataArg, uint32_t* dataBytes, bool* changesDeviceState, bool* answered) {
    return static_cast<EffectObject*>(effect)->prepareDeferred(method, args, argumentCount, result, dataArg, dataBytes,
                                                               changesDeviceState, answered);
}

void d3dxEffectRunDeferred(void* effect, uint32_t method, const uint32_t* args, const void* data, void* texture) {
    static_cast<EffectObject*>(effect)->runDeferred(method, args, data, static_cast<IUnknown*>(texture));
}
