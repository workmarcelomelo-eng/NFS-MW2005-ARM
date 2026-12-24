#pragma once
// The shadow under a car over a kerb. The game (sub_00743EA0) lays a mesh of 4x4 points on the ground, each 2 cm above the
// height it finds there, and joins them with straight lines. With one side of the car on the pavement the line from the road
// up to it passes under the pavement, which hides that part: a hole with straight edges under the car. The PC game does it too.
//
// Here each point rises to the highest step next to it, measured against the slope of the road, so that every square of the
// mesh is above the ground inside it. No points are added: it costs nothing in the picture. A road without steps keeps the
// game's own heights.
#include <algorithm>
#include <cmath>
#include <cstdint>

constexpr float kShadowStep = 0.4f;     // a kerb; what is higher is a wall and the shadow does not climb it
constexpr float kShadowNear = 2.5f;     // further from the others than this is no ground (the game's "none here")

// h: height of point (column i, row j) at h[(4 * j + i) * stride].
inline void car_shadow_over_steps(float* h, int stride) {
    float z[16], sorted[16];
    int n = 0;
    for (int k = 0; k < 16; ++k) { z[k] = h[k * stride]; if (std::fabs(z[k]) < 1e5f) sorted[n++] = z[k]; }
    if (n < 4) return;
    std::nth_element(sorted, sorted + n / 2, sorted + n);
    const float middle = sorted[n / 2];
    bool ground[16];
    for (int k = 0; k < 16; ++k) ground[k] = std::fabs(z[k] - middle) < kShadowNear;
    // The road's slope along the rows and the columns: the middle one of the steps between neighbours, which a kerb does not move.
    const auto slope = [&](int next, bool alongRow) {
        float d[12];
        int m = 0;
        for (int j = 0; j < (alongRow ? 4 : 3); ++j) for (int i = 0; i < (alongRow ? 3 : 4); ++i) {
            const int k = 4 * j + i;
            if (ground[k] && ground[k + next]) d[m++] = z[k + next] - z[k];
        }
        if (!m) return 0.0f;
        std::sort(d, d + m);
        return m & 1 ? d[m / 2] : (d[m / 2 - 1] + d[m / 2]) / 2;
    };
    const float across = slope(1, true), along = slope(4, false);
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
        const int k = 4 * j + i;
        if (!ground[k]) continue;
        float rise = 0;
        for (int b = std::max(j - 1, 0); b <= std::min(j + 1, 3); ++b) for (int a = std::max(i - 1, 0); a <= std::min(i + 1, 3); ++a) {
            const int q = 4 * b + a;
            if (!ground[q]) continue;
            const float step = (z[q] - across * a - along * b) - (z[k] - across * i - along * j);
            if (step <= kShadowStep) rise = std::max(rise, step);
        }
        if (rise > 0) h[k * stride] = z[k] + rise;
    }
}

// A point where the game's search finds no ground gets the height of the ground under the car's middle: on a slope that is
// inside the road or in the air, for as long as the search misses. Such a point is laid here on the plane of the others, told
// by how far they lie under the car, which follows the road. With no point found the last distance serves for a moment.
// found: which heights are ground; body: height of the car's own plane at each point; x, y: where the car is.
struct CarShadowLast { float gap = 0, x = 0, y = 0; int lost = -1; };   // lost: frames without ground, -1 never had any
constexpr float kShadowSunk = 0.2f;     // so far under the others the search found something beneath the road
constexpr int kShadowLostFrames = 20;
constexpr float kShadowLostMove = 6;    // metres in one frame: more is no driving
inline void car_shadow_fill(float* h, int stride, const bool* found, const float* body, CarShadowLast& last, float x, float y) {
    float d[24], gap[16];
    int n = 0;
    const auto middle = [](float* v, int m) {
        std::sort(v, v + m);
        return m & 1 ? v[m / 2] : (v[m / 2 - 1] + v[m / 2]) / 2;
    };
    for (int k = 0; k < 16; ++k) if (found[k]) { gap[k] = h[k * stride] - body[k]; ++n; }
    const bool near = std::hypot(x - last.x, y - last.y) < kShadowLostMove;
    last.x = x; last.y = y;
    if (!n) {
        if (last.lost < 0 || !near || ++last.lost > kShadowLostFrames) { last.lost = -1; return; }
        for (int k = 0; k < 16; ++k) h[k * stride] = body[k] + last.gap;
        return;
    }
    const auto slope = [&](int next, bool alongRow) {
        int m = 0;
        for (int j = 0; j < (alongRow ? 4 : 3); ++j) for (int i = 0; i < (alongRow ? 3 : 4); ++i) {
            const int k = 4 * j + i;
            if (found[k] && found[k + next]) d[m++] = gap[k + next] - gap[k];
        }
        return m ? middle(d, m) : 0.0f;
    };
    const float across = slope(1, true), along = slope(4, false);
    int m = 0;
    for (int k = 0; k < 16; ++k) if (found[k]) d[m++] = gap[k] - across * (k % 4) - along * (k / 4);
    const float base = middle(d, m);
    last.gap = base + 1.5f * (across + along); last.lost = 0;
    for (int k = 0; k < 16; ++k) {
        const float plane = base + across * (k % 4) + along * (k / 4);
        if (!found[k] || gap[k] < plane - kShadowSunk) h[k * stride] = body[k] + plane;
    }
}

// The shadow is drawn 2 cm over the road the game searches, with no margin in depth, and the road it draws is not always that
// one: where it is higher it covers the shadow. Moving a point straight towards the camera leaves it where it is in the
// picture and puts it in front. c: the rows that take a point to the screen (clip = dot(point, c[row])); the camera is where x, y and w are 0.
constexpr float kShadowPull = 0.15f;    // metres of road over it that no longer cover it
constexpr int kShadowVertex = 6;        // x, y, z, colour, texture u and v
// v: one of the shadow's three strips, 8 points. rise: measured from the road itself, which on a hill may be level with the camera.
inline void car_shadow_pull(float* v, const float* c, float rise) {
    const auto cross = [](const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; };
    const auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const float *a = c, *b = c + 4, *d = c + 12;
    float bd[3], da[3], ab[3], eye[3], side[3], length[3], up[3];
    cross(b, d, bd); cross(d, a, da); cross(a, b, ab);
    const float det = dot(a, bd);
    if (!(std::fabs(det) > 1e-6f)) return;
    for (int k = 0; k < 3; ++k) {
        eye[k] = -(a[3] * bd[k] + b[3] * da[k] + d[3] * ab[k]) / det;
        side[k] = v[kShadowVertex + k] - v[k];
        length[k] = v[6 * kShadowVertex + k] - v[k];
    }
    cross(side, length, up);
    const float size = std::sqrt(dot(up, up)) * (up[2] < 0 ? -1.0f : 1.0f);
    if (!(std::fabs(size) > 1e-6f)) return;
    for (int p = 0; p < 8; ++p) {
        float* q = v + kShadowVertex * p;
        const float to[3] = {eye[0] - q[0], eye[1] - q[1], eye[2] - q[2]};
        const float height = dot(to, up) / size;                       // of the camera, over the road here
        const float t = height > 2 * rise ? rise / height : 0.5f;      // half of the way at most
        for (int k = 0; k < 3; ++k) q[k] += to[k] * t;
    }
}
// That margin also puts the shadow in front of the lower 15 cm of the car itself, seen from low down (the garage). So the car
// marks its pixels in the stencil as it is painted, and the shadow is kept out of them.
enum class CarStencil { kNone, kMark, kAvoid };
constexpr int kCarStencilBit = 0x80;
inline CarStencil car_stencil(bool hasStencil, bool gameUsesIt, bool carPaint, bool writesDepth, bool shadow) {
    if (!hasStencil || gameUsesIt) return CarStencil::kNone;
    return shadow ? CarStencil::kAvoid : carPaint && writesDepth ? CarStencil::kMark : CarStencil::kNone;
}
// Marks from before the world was drawn are not the car's: the safe house first paints it mirrored under the floor. stale() is told
// of every draw to the screen; true = clear the marks before this one. In the street the cars come after the world: never.
struct CarMarks {
    bool any = false, covered = false;
    bool stale(CarStencil role, bool writesDepth) {
        if (role == CarStencil::kNone) covered = covered || (any && writesDepth);
        if (role != CarStencil::kMark) return false;
        const bool old = covered;
        any = true; covered = false;
        return old;
    }
};
// How the drawing side knows the shadow: a colour one step from the game's grey, the same with red and blue swapped.
inline uint32_t car_shadow_mark(uint32_t color) { return (color & 0xFF000000u) | 0x818081u; }
inline bool car_shadow_marked(uint32_t color) { return (color & 0xFFFFFFu) == 0x818081u; }

// The shadow's colour with less of its darkness, the top byte: 0 the game's own, 1 to 3 lighter and lighter.
inline uint32_t car_shadow_tone(uint32_t color, int tone) {
    constexpr uint32_t percent[] = {100, 75, 55, 35};
    if (tone < 1 || tone > 3) return color;
    return (color & 0xFFFFFFu) | ((color >> 24) * percent[tone] / 100) << 24;
}
