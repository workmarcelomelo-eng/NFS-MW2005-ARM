// Descriptor structs of ID3DXBaseEffect (D3DX9, d3dx9effect.h) filled from a parsed MojoShader effect.
// Pure C++ over mojoshader.h: no D3D headers and no guest heap, so the host test can check the layouts directly.
// The layouts are the 32-bit guest layouts: each struct is an array of dwords, and each string is a guest address.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include <functional>

#include "mojoshader.h"

namespace d3dx_effect_desc {

// D3DXPARAMETER_DESC: Name, Semantic, Class, Type, Rows, Columns, Elements, Annotations, StructMembers, Flags, Bytes.
constexpr uint32_t kParameterDwords = 11;
// D3DXTECHNIQUE_DESC: Name, Passes, Annotations.
constexpr uint32_t kTechniqueDwords = 3;
// D3DXPASS_DESC: Name, Annotations, pVertexShaderFunction, pPixelShaderFunction (the bytecode is not kept: 0, 0).
constexpr uint32_t kPassDwords = 4;
// D3DXEFFECT_DESC: Creator, Parameters, Techniques, Functions.
constexpr uint32_t kEffectDwords = 4;

// Guest address of a NUL-terminated copy of the host string. Always called with a non-null string.
using GuestString = std::function<uint32_t(const char*)>;

// The class and type values are the D3DX9 numbers (MOJOSHADER_symbolClass and MOJOSHADER_symbolType use the same ones).
inline void fillParameter(const MOJOSHADER_effectParam& param, const GuestString& guestString, uint32_t* out) {
    const MOJOSHADER_symbolTypeInfo& info = param.value.type;
    out[0] = guestString(param.value.name ? param.value.name : "");
    out[1] = guestString(param.value.semantic ? param.value.semantic : "");
    out[2] = info.parameter_class;
    out[3] = info.parameter_type;
    out[4] = info.rows;
    out[5] = info.columns;
    out[6] = info.elements;
    out[7] = param.annotation_count;
    out[8] = info.member_count;
    out[9] = 0;                          // Flags: MW's effects have no shared, literal or annotation-only parameters
    out[10] = param.value.value_count * 4u;  // Bytes: MojoShader stores every value as dwords
}

inline void fillTechnique(const MOJOSHADER_effectTechnique& technique, const GuestString& guestString, uint32_t* out) {
    out[0] = guestString(technique.name ? technique.name : "");
    out[1] = technique.pass_count;
    out[2] = technique.annotation_count;
}

inline void fillPass(const MOJOSHADER_effectPass& pass, const GuestString& guestString, uint32_t* out) {
    out[0] = guestString(pass.name ? pass.name : "");
    out[1] = pass.annotation_count;
    out[2] = 0;
    out[3] = 0;
}

// The index of the annotation called `name` among `count` annotations (a parameter's, technique's or pass's), or -1.
// MW reads the technique annotations "shader" and "shadowLevel" (GetAnnotationByName, then GetInt) to pick the
// technique and to decide whether the effect runs vertex shaders: with "shader" 0 it takes the fixed-function path
// (SetTransform) and never sets WorldViewProj.
inline int annotationByName(const MOJOSHADER_effectAnnotation* annotations, uint32_t count, const char* name) {
    if (!annotations || !name) return -1;
    for (uint32_t i = 0; i < count; ++i)
        if (annotations[i].name && std::strcmp(annotations[i].name, name) == 0) return int(i);
    return -1;
}

// The texture parameter a sampler reads, from the effect data. The sampler's SAMP_TEXTURE state holds an object index;
// that object (a named entry of the effect's object table) carries the name of the texture parameter it stands for
// (IDI_FILTER_FX: filter_sampler0 -> object 5 "FilterTexture0"). The sampler's own name is not used. Returns the
// parameter index, or -1 when the sampler has no texture state or the object has no name matching a parameter.
// The texture parameter an object of the effect's object table names (a Texture state's value), or -1.
inline int textureParamForObject(const MOJOSHADER_effect* fx, int object) {
    if (!fx || object <= 0 || object >= fx->object_count) return -1;
    const char* name = fx->objects[object].mapping.name;
    if (!name) return -1;
    for (int p = 0; p < fx->param_count; ++p)
        if (fx->params[p].value.name && std::strcmp(fx->params[p].value.name, name) == 0) return p;
    return -1;
}

inline int textureParamForSampler(const MOJOSHADER_effect* fx, const MOJOSHADER_samplerStateRegister& sampler) {
    if (!fx) return -1;
    for (uint32_t s = 0; s < sampler.sampler_state_count; ++s) {
        const MOJOSHADER_effectSamplerState& state = sampler.sampler_states[s];
        if (state.type != MOJOSHADER_SAMP_TEXTURE || !state.value.valuesI) continue;
        return textureParamForObject(fx, state.value.valuesI[0]);
    }
    return -1;
}

// Pass states that set a texture stage directly ("Texture[0] = <diffusemap>; MinFilter[0] = Linear;"). MW's ps_1_x
// passes (IDI_FE_FX) bind their texture this way: the shader has no constant table, so no sampler symbol names it.
// The state number is the D3DX state table index: 164 is Texture, 165-177 are the sampler states (the
// MOJOSHADER_samplerStateType value plus 160); MOJOSHADER_effectState::index is the stage.
constexpr int kPassStateTexture = 164;
constexpr int kPassStateSamplerLast = 177;
constexpr int kPassStateSamplerBase = 160;
inline bool isPassStageState(int type) { return type >= kPassStateTexture && type <= kPassStateSamplerLast; }

// A scalar array as SetBoolArray / SetIntArray / SetFloatArray take it (one dword per element) to the layout MojoShader
// reads (copy_parameter_data): element i in the first dword of its 16-byte slot, dword 4*i, the other three zero.
inline void packedScalarsToSlots(const void* packed, uint32_t count, uint32_t* slots) {
    const uint8_t* src = static_cast<const uint8_t*>(packed);
    for (uint32_t i = 0; i < count; ++i) {
        std::memset(slots + size_t(i) * 4u, 0, 16);
        std::memcpy(slots + size_t(i) * 4u, src + size_t(i) * 4u, 4);
    }
}

// D3DX_PARAMETER_SHARED: the parameter is shared by every effect of an ID3DXEffectPool ("shared int Cull_Mode;").
constexpr uint32_t kParameterShared = 1;

// The flags dword of each top-level parameter, read from the effect binary (MojoShader skips it): version token
// 0xFEFF0901, the offset of the tables (from byte 8), then parameter, technique, unknown and object counts, then per
// parameter its type offset, value offset, flags, annotation count and two dwords per annotation. Empty when the data
// does not have that layout.
inline std::vector<uint32_t> parameterFlags(const uint8_t* data, uint32_t size) {
    std::vector<uint32_t> flags;
    auto rd = [&](uint64_t at, uint32_t& v) {
        if (at + 4 > size) return false;
        std::memcpy(&v, data + at, 4);
        return true;
    };
    uint32_t version = 0, offset = 0, count = 0;
    if (!rd(0, version) || version != 0xFEFF0901u || !rd(4, offset)) return flags;
    uint64_t at = 8ull + offset;
    if (!rd(at, count)) return flags;
    at += 16;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t f = 0, annotations = 0;
        if (!rd(at + 8, f) || !rd(at + 12, annotations)) return {};
        flags.push_back(f);
        at += 16 + uint64_t(annotations) * 8;
    }
    return flags;
}

// D3DX writes a matrix parameter into the registers in the layout of the shader's constant table, not the effect's.
// MW's effects declare WorldViewProj, WorldView, LocalColourMatrix and the other matrices MATRIX_ROWS, while their
// vs_1_1 shaders' constant tables have them MATRIX_COLUMNS (dp4 against c0..c3), so D3DX uploads the transpose: register
// j holds column j. MojoShader copies the stored rows as they are (copy_parameter_data), which gave every world, car and
// sky draw a transposed WorldViewProj. True when the parameter needs that rewrite: float, stored by rows, read by
// columns from a float4 register set.
inline bool matrixNeedsTranspose(const MOJOSHADER_effectValue& param, const MOJOSHADER_symbol& symbol) {
    return param.type.parameter_type == MOJOSHADER_SYMTYPE_FLOAT && symbol.register_set == MOJOSHADER_SYMREGSET_FLOAT4 &&
           param.type.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_ROWS &&
           symbol.info.parameter_class == MOJOSHADER_SYMCLASS_MATRIX_COLUMNS && param.valuesF && param.type.rows > 0 &&
           param.type.columns > 0;
}

// How many float registers, counted from 0, hold everything the shader reads (`limit` when it is not known). Uploading
// the whole register file for every draw was 13 of the 16 GB the render thread copied in the opening scene.
inline uint32_t floatRegistersRead(const MOJOSHADER_parseData* parse, uint32_t limit) {
    if (!parse || parse->error_count > 0) return limit;
    uint32_t end = 0;
    for (int i = 0; i < parse->uniform_count; ++i) {
        const MOJOSHADER_uniform& u = parse->uniforms[i];
        if (u.type != MOJOSHADER_UNIFORM_FLOAT || u.constant) continue;
        end = std::max(end, uint32_t(u.index) + uint32_t(u.array_count > 0 ? u.array_count : 1));
    }
    return std::min(end, limit);
}

// Writes the symbol's registers from a MATRIX_ROWS parameter as columns. MojoShader stores row r of element e at
// valuesF[(e * rows + r) * 4]; register t of the symbol is column (t % columns) of element (t / columns), its
// component k the value in row k. The symbol may use fewer registers than the matrix has columns (float4x3 use of a
// float4x4: 3 registers). registerFile is the float4 register file of `registerCount` registers.
inline void writeMatrixColumns(const MOJOSHADER_effectValue& param, const MOJOSHADER_symbol& symbol, float* registerFile,
                               uint32_t registerCount) {
    const uint32_t rows = param.type.rows, columns = param.type.columns;
    const uint32_t elements = param.type.elements ? param.type.elements : 1;
    for (uint32_t t = 0; t < symbol.register_count; ++t) {
        const uint32_t reg = symbol.register_index + t, element = t / columns, column = t % columns;
        if (reg >= registerCount || element >= elements) break;
        float* out = registerFile + size_t(reg) * 4;
        for (uint32_t k = 0; k < 4; ++k)
            out[k] = k < rows && (size_t(element) * rows + k) * 4 + column < param.value_count
                         ? param.valuesF[(size_t(element) * rows + k) * 4 + column]
                         : 0.0f;
    }
}


// ----- ID3DXEffect calls queued for the render thread (Task 7 race performance) ------------------------------------
// Every effect call was a synchronous call: the game thread waited until the render thread had drained the queue
// and run it (1500 to 9600 such waits per race frame on the device). The calls listed here give the game nothing
// back but their HRESULT, and that depends only on what is fixed when the effect is built (handle tables, technique
// and pass counts) and on the technique the game selected last. The game thread answers them and queues the work in
// order with the device calls. Getters, name lookups (guest strings) and the rest stay synchronous.
// Answer: a handle lookup in the tables fixed at creation, answered on the game thread with nothing queued.
enum class EffectDeferral : uint8_t { Sync, Setter, Command, Answer };
struct EffectDeferredCall {
    EffectDeferral kind = EffectDeferral::Sync;
    uint32_t argumentCount = 0;       // stdcall arguments, `this` included
    uint32_t dataArg = 0;             // argument with the guest pointer to the bytes the call reads (0: none)
    uint32_t dataBytes = 0;           // how many bytes at that pointer (copied when the call is queued)
    bool changesDeviceState = false;  // runs pass states, shaders or constants on the device
};
constexpr uint32_t kEffectHandleBase = 0xF0000000u;       // d3dx_effect.cpp kHandleBase: handles are above it
constexpr uint32_t kEffectDeferredDataLimit = 64u * 1024u;  // larger copies stay synchronous

// How a call by vtable number can be queued. `args` are the guest arguments (args[0] = this).
inline EffectDeferredCall effectDeferredCall(uint32_t method, const uint32_t* args) {
    EffectDeferredCall call;
    auto setter = [&](uint32_t count, uint32_t dataArg, uint64_t bytes) {
        if (args[1] <= kEffectHandleBase) return call;  // a parameter name (guest string) or null: synchronous
        if (dataArg && (!args[dataArg] || bytes > kEffectDeferredDataLimit)) return call;
        call.kind = EffectDeferral::Setter;
        call.argumentCount = count;
        call.dataArg = dataArg;
        call.dataBytes = uint32_t(bytes);
        return call;
    };
    auto command = [&](uint32_t count, bool device) {
        call.kind = EffectDeferral::Command;
        call.argumentCount = count;
        call.changesDeviceState = device;
        return call;
    };
    switch (method) {
    case 20: return setter(4, 2, args[3]);                              // SetValue(h, data, bytes)
    case 22: case 26: case 30: return setter(3, 0, 0);                  // SetBool / SetInt / SetFloat: value in args[2]
    case 24: case 28: case 32: return setter(4, 2, uint64_t(args[3]) * 4u);   // Set{Bool,Int,Float}Array(h, data, n)
    case 34: return setter(3, 2, 16);                                   // SetVector(h, v)
    case 38: case 44: return setter(3, 2, 64);                          // SetMatrix / SetMatrixTranspose(h, m)
    case 36: return setter(4, 2, uint64_t(args[3]) * 16u);              // SetVectorArray(h, v, n)
    case 40: return setter(4, 2, uint64_t(args[3]) * 64u);              // SetMatrixArray(h, m, n)
    case 46:                                                            // SetMatrixTransposeArray(h, m, n)
        if (args[3] == 0 || args[3] > 256) return call;
        return setter(4, 2, uint64_t(args[3]) * 64u);
    case 78: return setter(5, 2, args[4]);                              // SetRawValue(h, data, offset, bytes)
    case 52: return setter(3, 0, 0);                                    // SetTexture(h, texture): object resolved when queued
    case 58:                                                            // SetTechnique(h)
        if (args[1] <= kEffectHandleBase) return call;
        return command(2, false);
    case 8:  // GetParameter(hContainer, index): top-level parameters only
        if (args[1] != 0) return call;
        call.kind = EffectDeferral::Answer; call.argumentCount = 3; return call;
    case 12: call.kind = EffectDeferral::Answer; call.argumentCount = 2; return call;  // GetTechnique(index)
    case 14:  // GetPass(hTechnique, index)
        if (args[1] <= kEffectHandleBase) return call;
        call.kind = EffectDeferral::Answer; call.argumentCount = 3; return call;
    case 59: call.kind = EffectDeferral::Answer; call.argumentCount = 1; return call;  // GetCurrentTechnique
    case 63: return command(3, true);   // Begin(passes*, flags): the pass count is written when queued
    case 64: return command(2, true);   // BeginPass(pass)
    case 65: return command(1, true);   // CommitChanges
    case 66: return command(1, true);   // EndPass
    case 67: return command(1, true);   // End
    default: return call;
    }
}

}  // namespace d3dx_effect_desc
