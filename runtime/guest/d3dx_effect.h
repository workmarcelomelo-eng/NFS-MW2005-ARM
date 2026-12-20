// D3DX9 effects for the guest: ID3DXEffect and ID3DXEffectPool over the host D3D9 device (Task 6, MW menu).
//
// The effect bytes (IDI_*_FX, D3DX9 effect format 0xFEFF0901) are parsed by the vendored MojoShader effect parser
// (MOJOSHADER_compileEffect). MojoShader keeps parameters, techniques and passes; this file supplies the backend
// callbacks (shaders are created on the host device, constants are uploaded in unmapUniformBufferMemory) and the
// guest-visible ID3DXEffect method table. Guest handles for the effect (kind 16) and pool (kind 17) come from
// d3d9_bridge.cpp; the method numbering is the ID3DXEffect vtable order (d3dx9effect.h).
#pragma once
#include <cstdint>

// Guest method numbering, first three entries are IUnknown (handled by the bridge).
namespace d3dx_effect_method {
constexpr uint32_t kCount = 79;   // ID3DXEffect: 0..78
constexpr uint32_t kPoolCount = 3; // ID3DXEffectPool: IUnknown only
}

// Creates the effect and returns a native object (IUnknown, references 1). The HRESULT is 0 on success.
// `device` is a native IDirect3DDevice9 (AddRef'd by the effect). `pool` is a native ID3DXEffectPool from
// d3dxCreateEffectPoolNative, or null: the effect then shares its `shared` parameters with the pool's other effects.
long d3dxCreateEffectNative(void* device, const uint8_t* data, uint32_t size, void* pool, void** outEffect);

// A new empty ID3DXEffectPool (native IUnknown, references 1).
void* d3dxCreateEffectPoolNative();

// Guest call dispatch for kind 16 (ID3DXEffect). `effect` is the native object returned above.
// `args[0]` is the guest `this`; `argumentCount` receives the stdcall argument count (with this).
uint32_t d3dxEffectDispatch(void* effect, uint32_t method, const uint32_t* args, uint32_t* argumentCount);

// Effect calls queued for the render thread (d3d9_render_thread.inc, d3dx_effect_desc::effectDeferredCall).
// Game thread: true when the call can be queued; then argumentCount, result (the HRESULT the guest gets), the
// argument whose bytes must be copied (dataArg, dataBytes; 0 = none) and whether it changes device state are set.
// The pass count of Begin is written to the guest here. answered: a handle lookup answered here, nothing to queue.
bool d3dxEffectPrepareDeferred(void* effect, uint32_t method, const uint32_t* args, uint32_t* argumentCount,
                               uint32_t* result, uint32_t* dataArg, uint32_t* dataBytes, bool* changesDeviceState,
                               bool* answered);
// Render thread: runs a queued call. `data` is the copied bytes, `texture` the native texture of SetTexture.
void d3dxEffectRunDeferred(void* effect, uint32_t method, const uint32_t* args, const void* data, void* texture);
