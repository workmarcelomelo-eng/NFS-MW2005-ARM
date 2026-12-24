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

// The shadow's colour with less of its darkness, the top byte: 0 the game's own, 1 to 3 lighter and lighter.
inline uint32_t car_shadow_tone(uint32_t color, int tone) {
    constexpr uint32_t percent[] = {100, 75, 55, 35};
    if (tone < 1 || tone > 3) return color;
    return (color & 0xFFFFFFu) | ((color >> 24) * percent[tone] / 100) << 24;
}
