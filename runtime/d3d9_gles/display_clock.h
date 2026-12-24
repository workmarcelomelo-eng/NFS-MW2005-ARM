#pragma once
// The panel's refresh counter, read from the kernel (DRM). A second, read-only use of the card SDL draws on: asking for
// the counter needs neither the screen's ownership nor libdrm. The structures are the kernel's (drm.h, drm_mode.h).
// NFSMW_PACE_CLOCK=<Hz>: an imitation counter, for machines without DRM (tests).
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

namespace display_clock {

struct Resources { uint64_t fbs, crtcs, connectors, encoders; uint32_t nFbs, nCrtcs, nConnectors, nEncoders, minW, maxW, minH, maxH; };
struct Crtc { uint64_t connectors; uint32_t nConnectors, id, fb, x, y, gamma, valid; uint8_t mode[68]; };
union Vblank {
    struct { uint32_t type, sequence; unsigned long signal; } request;
    struct { uint32_t type, sequence; long sec, usec; } reply;
};
static_assert(sizeof(Resources) == 64 && sizeof(Crtc) == 104, "kernel layout");

inline uint64_t nowNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000000000ull + t.tv_nsec;
}

class Clock {
public:
    ~Clock() { if (fd_ >= 0) close(fd_); }
    // Finds the panel in use. Call once the game has its picture on screen.
    bool open() {
        if (const char* e = std::getenv("NFSMW_PACE_CLOCK")) if (std::atof(e) > 0) { fakeNs_ = 1e9 / std::atof(e); return true; }
        for (int card = 0; card < 4; ++card) {
            char path[32];
            std::snprintf(path, sizeof path, "/dev/dri/card%d", card);
            const int fd = ::open(path, O_RDWR | O_CLOEXEC);
            if (fd < 0) continue;
            uint32_t ids[16] = {};
            Resources r{};
            r.crtcs = reinterpret_cast<uintptr_t>(ids);
            r.nCrtcs = 16;
            if (ioctl(fd, _IOWR('d', 0xA0, Resources), &r) == 0) {
                for (uint32_t i = 0; i < r.nCrtcs && i < 16; ++i) {
                    Crtc c{};
                    c.id = ids[i];
                    if (ioctl(fd, _IOWR('d', 0xA1, Crtc), &c) != 0 || !c.valid) continue;
                    fd_ = fd;
                    pipe_ = i;
                    uint32_t n; uint64_t t;
                    if (read(n, t)) return true;
                    fd_ = -1;
                }
            }
            close(fd);
        }
        return false;
    }
    // The last refresh: its number and when it was.
    bool read(uint32_t& refresh, uint64_t& ns) const {
        if (fakeNs_ > 0) {
            refresh = static_cast<uint32_t>(nowNs() / fakeNs_);
            ns = static_cast<uint64_t>(refresh * fakeNs_);
            return true;
        }
        if (fd_ < 0) return false;
        Vblank v{};
        v.request.type = 1u /* relative */ | (pipe_ << 1);   // zero refreshes from now: answers at once
        for (int tries = 0; ioctl(fd_, _IOWR('d', 0x3A, Vblank), &v) != 0; ++tries) {
            if (errno != EINTR || tries == 5) return false;
            v = {};
            v.request.type = 1u | (pipe_ << 1);
        }
        refresh = v.reply.sequence;
        ns = static_cast<uint64_t>(v.reply.sec) * 1000000000ull + static_cast<uint64_t>(v.reply.usec) * 1000ull;
        return true;
    }
    // Sleeps until refresh `target`, given the period. false: the counter did not get there in time (not to be trusted).
    bool waitFor(uint32_t target, double periodNs, uint32_t& refresh) const {
        uint64_t at;
        if (!read(refresh, at)) return false;
        const int32_t left = static_cast<int32_t>(target - refresh);
        if (left <= 0) return true;
        if (left > 8) return false;
        const uint64_t due = at + static_cast<uint64_t>(left * periodNs) + 200000;
        if (due > nowNs() + static_cast<uint64_t>((left + 1) * periodNs)) return false;   // times of another clock
        timespec t{static_cast<time_t>(due / 1000000000ull), static_cast<long>(due % 1000000000ull)};
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) == EINTR) {}   // a signal is not the hour
        for (int i = 0; i < 12; ++i) {
            if (!read(refresh, at)) return false;
            if (static_cast<int32_t>(target - refresh) <= 0) return true;
            timespec bit{0, 300000};
            nanosleep(&bit, nullptr);
        }
        return false;
    }
private:
    int fd_ = -1;
    uint32_t pipe_ = 0;
    double fakeNs_ = 0;
};

}  // namespace display_clock
