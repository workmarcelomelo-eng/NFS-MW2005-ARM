#pragma once
// The car paint with the reflection off. The paint always adds what the car reflects, a cube of six pictures of the
// surroundings. With the reflection off the game clears the six to black once and leaves them: the paint gets no light from
// around it and the car looks much darker than the street. Here they get the even light of a day in the city instead.
// Same one clear as before: it costs nothing.
#include <cstdint>

constexpr uint32_t kCarSurroundings = 0xFF6B6B6Bu;      // even in every direction, so it draws no edges on the paint; measured against the live reflection (docs, 32)

// The colour to clear a view with. view: the game's number (5 to 10 are the six sides of the cube);
// live: g_CarEnvironmentMapEnable in use, 0 when nothing will be drawn over it.
inline uint32_t car_unlit_color(uint32_t color, uint32_t view, uint32_t live) {
    return !live && view >= 5 && view <= 10 ? kCarSurroundings : color;
}
