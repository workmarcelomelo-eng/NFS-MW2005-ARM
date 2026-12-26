// runtime/common/steady_time.h, against the game's own arithmetic (sub_00661280, sub_0065C6D0 and sub_00642E60).
#include "steady_time.h"
#include <cstdint>
#include <cstdio>
#include <map>
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++bad; } } while (0)

struct Game {
    steady_time::Clock clock;
    float left = 0, kept = 0;
    uint32_t ticks = 0, seen = 0;
    int steps(float seconds, double refreshNs, bool held) {
        if (held) seconds = clock.frame(seconds, refreshNs, true);
        seconds = std::min(seconds + left, 4.0f / 60);
        const int units = static_cast<int>(seconds * 3600 + 0.5f);
        left = seconds - static_cast<int>(units * 1.1111111f + 0.5f) * 0.00025f;
        ticks += static_cast<uint32_t>(units / 3600.0f * 4000 + 0.5f);
        const float gone = (ticks - seen) * 0.00025f;
        seen = ticks;
        if (held) kept = clock.kept(kept);
        const float all = gone * 60 + kept;
        const int n = static_cast<int>(all);
        kept = all - n;
        return n;
    }
};
static std::map<int, int> run(bool steady, double hz, float phase, double jitterNs = 0, int frames = 3000) {
    Game g; g.kept = phase;
    std::map<int, int> count;
    unsigned seed = 1; double last = 0;
    for (int i = 0; i < frames; ++i) {
        seed = seed * 1103515245u + 12345u;
        const double off = ((seed >> 16) % 1001 / 1000.0 - 0.5) * 2 * jitterNs;      // the frame's own start wanders
        const float seconds = static_cast<float>((2e9 / hz + off - last) / 1e9);
        last = off;
        const int n = g.steps(seconds, 1e9 / hz, steady);
        if (i >= 10) ++count[n];
    }
    return count;
}
int main() {
    CHECK(run(false, 60.5, 0.5f)[1] > 40);                             // the defect: about one frame in 60
    for (double hz : {59.3, 60.0, 60.5}) for (float phase = 0; phase < 1; phase += 0.02f) for (double jitter : {0.0, 3e6}) {
        const auto c = run(true, hz, phase, jitter);
        if (c.size() != 1 || c.begin()->first != 2) { std::printf("%.1f Hz, phase %.2f, jitter %.0f: %zu kinds\n", hz, phase, jitter, c.size()); ++bad; }
    }
    {   // slower frames: no time is lost or made up
        steady_time::Clock c; double real = 0, told = 0;
        for (int i = 0; i < 3000; ++i) { const float s = (i % 5 == 0 ? 0.050f : i % 7 == 0 ? 0.041f : 0.0331f); real += s; told += c.frame(s, 1e9 / 60.0, true); }
        CHECK(std::fabs(told / real - 1) < 0.004);
    }
    {   // the game was told to wait a refresh for the line of frames to go (present_pacer.h): the screen did not
        steady_time::Clock c;
        const float two = c.frame(2 / 60.5f, 1e9 / 60.5, true);
        CHECK(c.frame(3 / 60.5f, 1e9 / 60.5, true, 1e9 / 60.5) == two && c.frame(2 / 60.5f, 1e9 / 60.5, true) == two);
        CHECK(c.frame(0.8f, 1e9 / 60.5, true, 1e9 / 60.5) == 0.8f);
    }
    {   // a load, no pacing, or a panel of another rate: the time as measured
        steady_time::Clock c;
        CHECK(c.frame(0.8f, 1e9 / 60.5, true) == 0.8f && !c.on());
        CHECK(c.frame(0.0331f, 1e9 / 60.5, false) == 0.0331f && c.kept(0.01f) == 0.01f);
        CHECK(c.frame(0.0331f, 1e9 / 50.0, true) == 0.0331f && c.frame(0.0331f, 0, true) == 0.0331f);
        CHECK(c.frame(0.0331f, 1e9 / 60.5, true) > 0.0333f && c.on());
    }
    return bad != 0;
}
