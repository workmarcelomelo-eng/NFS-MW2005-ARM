#pragma once
// NFSMW_BENCH=1: the game opens straight in the career's opening scene (event 16.1.0: the cars crossing the city, drawn by
// the game itself, always the same way) and every frame of it is written down. It is the measurement that compares builds
// and settings: nobody drives, so two runs show the same thing (docs/PERFORMANCE.md, 28; package tests/bench_scene.sh).
//
// The way in is the studio's own switch, still in speed.exe: SkipFE and the event to start.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <time.h>
#include <vector>

namespace bench {
struct Frame { double atMs, ms, cpuMs; uint32_t draws; };
inline bool on() {
    static const bool v = [] { const char* e = std::getenv("NFSMW_BENCH"); return e && std::atoi(e) > 0; }();
    return v;
}
// Guest addresses in speed.exe (1.3): SkipFE, its event name (16 bytes), SkipMovies.
template <class Write32, class Copy> void openScene(Write32 write32, Copy copy) {
    if (!on()) return;
    const char* event = std::getenv("NFSMW_BENCH_EVENT");
    char name[16] = {};
    std::strncpy(name, event && *event ? event : "16.1.0", sizeof(name) - 1);
    write32(0x926064u, 1u);
    copy(0x926068u, name, sizeof(name));
    write32(0x926144u, 1u);
    std::printf("[NFSMW BENCH] opening event %s\n", name);
}
class Recorder {
    using Clock = std::chrono::steady_clock;
    std::mutex m_;
    std::vector<Frame> frames_;
    bool running_ = false, done_ = false;
    Clock::time_point start_, last_;
    double lastCpu_ = 0;
    static double cpuMs() { timespec t{}; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
    void write() {
        running_ = false; done_ = true;
        if (FILE* f = std::fopen("bench_scene.txt", "w")) {
            for (const Frame& x : frames_) std::fprintf(f, "%.2f %.2f %.2f %u\n", x.atMs, x.ms, x.cpuMs, x.draws);
            std::fclose(f);
        }
        std::printf("[NFSMW BENCH] scene over: %zu frames in %.1f s\n", frames_.size(), frames_.empty() ? 0.0 : frames_.back().atMs / 1e3);
        std::fflush(stdout);
    }
public:
    // The scene starts when its animation is opened and ends when the race's own panel is.
    void file(const std::string& name) {
        std::lock_guard<std::mutex> l(m_);
        if (done_) return;
        if (name == "IntroNisDD.bin") { frames_.clear(); frames_.reserve(16384); running_ = true; start_ = last_ = Clock::now(); lastCpu_ = -1; }
        else if (running_ && name == "HUDTEXRACE.BIN" && Clock::now() - start_ > std::chrono::seconds(5)) write();
    }
    void frame(uint32_t draws) {
        std::lock_guard<std::mutex> l(m_);
        if (!running_) return;
        const auto now = Clock::now();
        const double cpu = cpuMs(), at = std::chrono::duration<double, std::milli>(now - start_).count();
        if (lastCpu_ >= 0) frames_.push_back({at, std::chrono::duration<double, std::milli>(now - last_).count(), cpu - lastCpu_, draws});
        last_ = now; lastCpu_ = cpu;
        if (at > 120000) write();
    }
};
inline Recorder& recorder() { static Recorder r; return r; }
inline void file(const std::string& name) { if (on()) recorder().file(name); }
inline void frame(uint32_t draws) { if (on()) recorder().frame(draws); }
}  // namespace bench
