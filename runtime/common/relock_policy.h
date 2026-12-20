#pragma once
// How LockRect on a level of an uncompressed 2D texture is served (runtime/guest/d3d9_render_thread.inc).
// MW locks one 32-bit texture level every frame, whole and with flags 0. The GLES layer reports every texture as
// D3DPOOL_DEFAULT, so those locks always waited for the render thread to finish the queued frame.
#include <cstdint>

enum class RelockPath {
    Sync,      // wait for the render thread, as before
    Fresh,     // never written: a zeroed buffer, nothing to wait for
    ReadBack,  // written before: read the contents once, keep a guest-side copy
    Retained,  // the guest-side copy is current
};

struct RelockQuery {
    uint32_t format = 0;        // D3DFORMAT
    bool renderTarget = false;  // the GPU writes it
    bool escaped = false;       // a surface was handed out, or a copy went into it: other writers exist
    bool wholeLevel = true;     // no rectangle
    bool touched = false;       // locked before
    bool retained = false;      // a guest-side copy exists
};

// The formats whose native lock has 4 bytes per texel: A8R8G8B8, X8R8G8B8, A8B8G8R8, X8B8G8R8.
inline bool relockFormat(uint32_t format) { return format == 21 || format == 22 || format == 32 || format == 33; }

inline RelockPath relockPath(const RelockQuery& q) {
    if (!relockFormat(q.format) || q.renderTarget || q.escaped || !q.wholeLevel) return RelockPath::Sync;
    if (q.retained) return RelockPath::Retained;
    return q.touched ? RelockPath::ReadBack : RelockPath::Fresh;
}
