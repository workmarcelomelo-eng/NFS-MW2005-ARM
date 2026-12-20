#pragma once
// IDirect3DDevice9::StretchRect on GL: the D3D rectangles of a copy turned into glBlitFramebuffer coordinates.
//
// D3D rows count from the top. The runtime keeps two GL layouts:
//   - texture targets (render-target textures, CreateRenderTarget surfaces) are drawn flipped, so GL row r is
//     D3D row r (see m_rtFlip in d3d9_gles.cpp);
//   - the back buffer is drawn unflipped, so GL row r is D3D row height-1-r.
// The blit maps the source box onto the destination box linearly, and GL allows reversed edges, so the copy
// keeps the D3D orientation by passing, for each side, the GL row of the D3D bottom edge first and the GL row
// of the D3D top edge second.
#include <cstdint>

struct StretchBox { int32_t x0, y0, x1, y1; };   // GL coordinates, edges may be reversed (that is a flip)

struct StretchSide {
    uint32_t width, height;   // surface size
    bool topRowFirst;         // GL row 0 is the D3D top row (texture targets)
    bool hasRect;             // false: the whole surface
    int32_t left, top, right, bottom;
};

inline StretchBox stretchGLBox(const StretchSide& s) {
    int32_t l = 0, t = 0, r = static_cast<int32_t>(s.width), b = static_cast<int32_t>(s.height);
    if (s.hasRect) { l = s.left; t = s.top; r = s.right; b = s.bottom; }
    const int32_t h = static_cast<int32_t>(s.height);
    const int32_t yTop = s.topRowFirst ? t : h - t;
    const int32_t yBottom = s.topRowFirst ? b : h - b;
    return {l, yBottom, r, yTop};
}

// The rectangle is inside the surface and not empty (D3D9 rejects anything else with D3DERR_INVALIDCALL).
inline bool stretchRectValid(const StretchSide& s) {
    if (!s.hasRect) return s.width > 0 && s.height > 0;
    return s.left >= 0 && s.top >= 0 && s.left < s.right && s.top < s.bottom &&
           s.right <= static_cast<int32_t>(s.width) && s.bottom <= static_cast<int32_t>(s.height);
}
