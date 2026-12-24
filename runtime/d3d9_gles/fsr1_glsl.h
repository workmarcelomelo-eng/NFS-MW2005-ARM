#pragma once
// Edge-following enlargement for the last step to the screen: the EASU pass of AMD FidelityFX Super Resolution 1.0
// (ffx_fsr1.h, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT), written again for OpenGL ES 3.0. Changed for a small
// GPU: where the four pixels around the point are nearly alike the plain filter gives the same picture and is used
// instead, which leaves the twelve-pixel filter for the edges.
// Expects v_uv (0..1 over the picture), u_tex and u_size (the picture's size in pixels).

inline const char* fsr1VertexSource() {
    return "#version 300 es\n"
           "in vec2 a_pos; in vec2 a_uv; out highp vec2 v_uv;\n"
           "void main(){ gl_Position = vec4(a_pos, 0.0, 1.0); v_uv = a_uv; }\n";
}

inline const char* fsr1FragmentSource() {
    return R"(#version 300 es
precision mediump float;
precision highp int;
uniform mediump sampler2D u_tex;
uniform highp vec2 u_size;
in highp vec2 v_uv;
out vec4 color;

float luma(vec3 c) { return c.g + 0.5 * (c.r + c.b); }

// One of the four pixels' cross of neighbours: adds to the edge's direction and to how much of an edge it is.
void edge(inout vec2 dir, inout float len, float w, float up, float left, float mid, float right, float down) {
    float dc = right - mid, cb = mid - left;
    float dx = right - left;
    dir.x += dx * w;
    float lx = clamp(abs(dx) / max(max(abs(dc), abs(cb)), 1.0e-3), 0.0, 1.0);
    len += lx * lx * w;
    float ec = down - mid, ca = mid - up;
    float dy = down - up;
    dir.y += dy * w;
    float ly = clamp(abs(dy) / max(max(abs(ec), abs(ca)), 1.0e-3), 0.0, 1.0);
    len += ly * ly * w;
}

void tap(inout vec3 sum, inout float weight, vec2 off, vec2 dir, vec2 len2, float lob, float clp, vec3 c) {
    vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x))) * len2;
    float d2 = min(dot(v, v), clp);
    float wb = 0.4 * d2 - 1.0, wa = lob * d2 - 1.0;
    wb *= wb;
    wa *= wa;
    wb = 1.5625 * wb - 0.5625;
    float w = wb * wa;
    sum += c * w;
    weight += w;
}

void main() {
    highp vec2 at = v_uv * u_size - 0.5;
    highp vec2 base = floor(at);
    vec2 p = vec2(at - base);
    ivec2 i = ivec2(base), top = ivec2(u_size) - 1;
#define PX(x, y) texelFetch(u_tex, clamp(i + ivec2(x, y), ivec2(0), top), 0).rgb
    //      b c
    //    e f g h
    //    i j k l
    //      n o
    vec3 f = PX(0, 0), g = PX(1, 0), j = PX(0, 1), k = PX(1, 1);
    vec3 low = min(min(f, g), min(j, k)), high = max(max(f, g), max(j, k));
    vec3 range = high - low;
    if (max(range.r, max(range.g, range.b)) < 0.04) {
        color = vec4(mix(mix(f, g, p.x), mix(j, k, p.x), p.y), 1.0);
        return;
    }
    vec3 b = PX(0, -1), c = PX(1, -1), e = PX(-1, 0), h = PX(2, 0), ii = PX(-1, 1), l = PX(2, 1), n = PX(0, 2), o = PX(1, 2);
    float lf = luma(f), lg = luma(g), lj = luma(j), lk = luma(k);
    vec2 dir = vec2(0.0);
    float len = 0.0;
    edge(dir, len, (1.0 - p.x) * (1.0 - p.y), luma(b), luma(e), lf, lg, lj);
    edge(dir, len, p.x * (1.0 - p.y), luma(c), lf, lg, luma(h), lk);
    edge(dir, len, (1.0 - p.x) * p.y, lf, luma(ii), lj, lk, luma(n));
    edge(dir, len, p.x * p.y, lg, lj, lk, luma(l), luma(o));
    float d = dot(dir, dir);
    dir = d < 1.0e-4 ? vec2(1.0, 0.0) : dir * inversesqrt(d);
    len *= 0.5;
    len *= len;
    float stretch = 1.0 / max(abs(dir.x), abs(dir.y));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 - 0.29 * len;
    float clp = 1.0 / lob;
    vec3 sum = vec3(0.0);
    float weight = 0.0;
#define TAP(x, y, c) tap(sum, weight, vec2(x, y) - p, dir, len2, lob, clp, c)
    TAP(0.0, -1.0, b); TAP(1.0, -1.0, c);
    TAP(-1.0, 0.0, e); TAP(0.0, 0.0, f); TAP(1.0, 0.0, g); TAP(2.0, 0.0, h);
    TAP(-1.0, 1.0, ii); TAP(0.0, 1.0, j); TAP(1.0, 1.0, k); TAP(2.0, 1.0, l);
    TAP(0.0, 2.0, n); TAP(1.0, 2.0, o);
    color = vec4(clamp(sum / weight, low, high), 1.0);
}
)";
}
