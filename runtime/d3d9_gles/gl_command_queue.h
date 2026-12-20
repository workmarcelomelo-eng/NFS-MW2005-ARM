#pragma once
// Queue of commands from one recording thread (the render thread) to a worker thread (the GL thread).
//
// The driver is almost half of the render thread's time in a race (docs/PERFORMANCE.md section 11). With the
// queue on, the render thread only writes each GL call that survives the state filter into a ring, and the GL
// thread, which owns the context, executes them in the same order.
//   post      runs f later; f is copied, so it must hold values, not references to things that go away
//   postData  the same, with a copy of n bytes the caller may reuse at once
//   call      runs f on the GL thread after everything posted before, and returns its result (waits)
//   flush     hands over what is recorded so far; needed before waiting for an effect of it
// On any thread but the recording one, and while the queue is off, all of them run f in place.
//
// No GL in here: the host test (tests/runtime/test_gl_command_queue.cpp) runs it as it is.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <type_traits>

namespace glq {

// Per-frame counters, read by the render thread's report.
struct Stats {
    uint64_t commands = 0, bytes = 0, calls = 0;         // recording thread
    uint64_t callWaitNs = 0, fullWaitNs = 0;             // recording thread: waiting for a result / for room
    std::atomic<uint64_t> idleNs{0};                     // GL thread: nothing to do
};

struct Header { void (*run)(void*); uint32_t size; uint32_t pad; };   // run == nullptr: skip to the ring's start
static_assert(sizeof(Header) == 16, "commands are 16-byte aligned");

struct Queue {
    std::unique_ptr<uint8_t[]> memory;
    uint8_t* ring = nullptr;
    size_t size = 0;                        // power of two
    uint64_t write = 0;                     // recording thread: next byte to write
    uint64_t seenRead = 0;                  // recording thread: last value of read it saw
    uint32_t pending = 0;                   // commands written and not published
    std::atomic<uint64_t> published{0};     // the GL thread may read up to here
    std::atomic<uint64_t> read{0};          // the GL thread has finished up to here
    std::atomic<bool> sleeping{false}, waiting{false}, quit{false};
    std::mutex m;
    std::condition_variable cvWork, cvDone;
    std::thread thread;
    Stats stats;
};

inline Queue& q() { static Queue v; return v; }
inline bool& recordingFlag() { static thread_local bool v = false; return v; }
inline bool recording() { return recordingFlag(); }
inline Stats& stats() { return q().stats; }

constexpr uint32_t kBatch = 64;   // commands per hand-over: a wake-up costs more than writing a command

inline uint64_t nowNs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

inline void publish() {
    Queue& s = q();
    s.pending = 0;
    s.published.store(s.write, std::memory_order_seq_cst);
    if (s.sleeping.load(std::memory_order_seq_cst)) { std::lock_guard<std::mutex> l(s.m); s.cvWork.notify_one(); }
}

// Waits until the GL thread has finished everything up to byte `until`.
inline void waitRead(uint64_t until) {
    Queue& s = q();
    s.seenRead = s.read.load(std::memory_order_acquire);
    if (s.seenRead >= until) return;
    std::unique_lock<std::mutex> l(s.m);
    s.waiting.store(true, std::memory_order_seq_cst);
    s.cvDone.wait(l, [&] { return (s.seenRead = s.read.load(std::memory_order_seq_cst)) >= until; });
    s.waiting.store(false, std::memory_order_seq_cst);
}

// Room for a command of n bytes (header included, a multiple of 16) without a wrap inside it.
inline uint8_t* reserve(size_t n) {
    Queue& s = q();
    const size_t at = static_cast<size_t>(s.write & (s.size - 1));
    const size_t skip = at + n > s.size ? s.size - at : 0;
    const uint64_t end = s.write + skip + n;
    if (end - s.seenRead > s.size) {
        const uint64_t t0 = nowNs();
        publish();
        waitRead(end - s.size);
        s.stats.fullWaitNs += nowNs() - t0;
    }
    if (skip) { new (s.ring + at) Header{nullptr, static_cast<uint32_t>(skip), 0}; s.write += skip; }
    return s.ring + (s.write & (s.size - 1));
}

inline void commit(size_t n) {
    Queue& s = q();
    s.write += n;
    ++s.stats.commands; s.stats.bytes += n;
    if (++s.pending >= kBatch) publish();
}

inline void flush() { if (recording() && q().pending) publish(); }

template <class F> void post(F f) {
    if (!recording()) { f(); return; }
    static_assert(std::is_trivially_copyable<F>::value, "posted commands hold plain values only");
    static_assert(alignof(F) <= 16, "alignment");
    constexpr size_t n = sizeof(Header) + ((sizeof(F) + 15) & ~size_t(15));
    uint8_t* p = reserve(n);
    new (p) Header{[](void* a) { (*static_cast<F*>(a))(); }, static_cast<uint32_t>(n), 0};
    new (p + sizeof(Header)) F(f);
    commit(n);
}

template <class F> auto call(F f) -> decltype(f()) {
    using R = decltype(f());
    if (!recording()) return f();
    Queue& s = q();
    const uint64_t t0 = nowNs();
    ++s.stats.calls;
    if constexpr (std::is_void<R>::value) {
        F* pf = &f;
        post([pf] { (*pf)(); });
        publish();
        waitRead(s.write);
        s.stats.callWaitNs += nowNs() - t0;
    } else {
        R result{};
        F* pf = &f; R* pr = &result;
        post([pf, pr] { *pr = (*pf)(); });
        publish();
        waitRead(s.write);
        s.stats.callWaitNs += nowNs() - t0;
        return result;
    }
}

template <class F> void postData(const void* data, size_t bytes, F f) {
    if (!recording()) { f(data); return; }
    static_assert(std::is_trivially_copyable<F>::value, "posted commands hold plain values only");
    struct Holder { alignas(16) F f; };
    const size_t n = sizeof(Header) + sizeof(Holder) + ((bytes + 15) & ~size_t(15));
    if (n > q().size / 4) { call([&] { f(data); }); return; }   // too big to copy: the GL thread reads the caller's memory
    uint8_t* p = reserve(n);
    new (p) Header{[](void* a) { Holder* h = static_cast<Holder*>(a); h->f(static_cast<const uint8_t*>(a) + sizeof(Holder)); }, static_cast<uint32_t>(n), 0};
    new (p + sizeof(Header)) Holder{f};
    std::memcpy(p + sizeof(Header) + sizeof(Holder), data, bytes);
    commit(n);
}

inline void workerLoop() {
    Queue& s = q();
    uint64_t at = s.read.load(std::memory_order_relaxed);
    for (;;) {
        uint64_t end = s.published.load(std::memory_order_acquire);
        if (end == at) {
            const uint64_t t0 = nowNs();
            std::unique_lock<std::mutex> l(s.m);
            s.sleeping.store(true, std::memory_order_seq_cst);
            s.cvWork.wait(l, [&] { return (end = s.published.load(std::memory_order_seq_cst)) != at || s.quit.load(); });
            s.sleeping.store(false, std::memory_order_seq_cst);
            s.stats.idleNs += nowNs() - t0;
            if (end == at) return;   // quit, and nothing left
        }
        // `read` is stored every few commands, at the end and whenever the recording thread waits: each store makes
        // this in-order core wait for all its earlier writes.
        uint32_t unread = 0;
        while (at != end) {
            Header* h = reinterpret_cast<Header*>(s.ring + (at & (s.size - 1)));
            const uint32_t n = h->size;
            if (h->run) h->run(h + 1);
            at += n;
            if (at != end && ++unread < 16 && !s.waiting.load(std::memory_order_relaxed)) continue;
            unread = 0;
            s.read.store(at, std::memory_order_seq_cst);
            if (s.waiting.load(std::memory_order_seq_cst)) { std::lock_guard<std::mutex> l(s.m); s.cvDone.notify_one(); }
        }
    }
}

// Starts the worker and makes the calling thread the recording one. enter runs on the worker first (it takes
// the GL context); false from it = the queue stays off. leave runs on the worker at the end.
inline bool start(size_t bytes, std::function<bool()> enter, std::function<void()> leave) {
    Queue& s = q();
    if (recording() || s.thread.joinable()) return false;
    size_t size = 4096;
    while (size < bytes) size *= 2;
    s.memory.reset(new uint8_t[size + 15]);
    s.ring = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(s.memory.get()) + 15) & ~uintptr_t(15));
    s.size = size;
    s.write = s.seenRead = 0; s.pending = 0;
    s.published = 0; s.read = 0; s.quit = false; s.sleeping = false; s.waiting = false;
    int state = 0;   // 1 entered, 2 refused
    s.thread = std::thread([&s, &state, enter, leave] {
        const bool ok = enter();
        { std::lock_guard<std::mutex> l(s.m); state = ok ? 1 : 2; s.cvDone.notify_one(); }
        if (!ok) return;
        workerLoop();
        leave();
    });
    { std::unique_lock<std::mutex> l(s.m); s.cvDone.wait(l, [&] { return state != 0; }); }
    if (state == 2) { s.thread.join(); s.memory.reset(); return false; }
    recordingFlag() = true;
    return true;
}

// Runs what is left and ends the worker. On the recording thread.
inline void stop() {
    if (!recording()) return;
    Queue& s = q();
    publish();
    { std::lock_guard<std::mutex> l(s.m); s.quit = true; s.cvWork.notify_one(); }
    s.thread.join();
    recordingFlag() = false;
    s.memory.reset();
}

// --- Vertices and indices in the caller's memory (D3D's Draw*PrimitiveUP) ------------------------------
struct ClientAttrib { const void* ptr; int stride; int bytes; };   // bytes: size of one element; stride 0 = bytes

// The one block that holds vertices first .. first + count - 1 of every attribute. false: no such block (none,
// or arrays far apart), so the draw must run while the caller's memory is still there.
inline bool clientSpan(const ClientAttrib* a, int n, int64_t first, int64_t count, const uint8_t*& lo, size_t& bytes) {
    if (n <= 0 || count <= 0) return false;
    uintptr_t from = UINTPTR_MAX, to = 0;
    uint64_t wanted = 0;
    for (int i = 0; i < n; ++i) {
        const int64_t stride = a[i].stride ? a[i].stride : a[i].bytes;
        const uintptr_t b = reinterpret_cast<uintptr_t>(a[i].ptr) + static_cast<uintptr_t>(first * stride);
        from = std::min(from, b);
        to = std::max(to, b + static_cast<uintptr_t>((count - 1) * stride + a[i].bytes));
        wanted += static_cast<uint64_t>(count * std::max<int64_t>(stride, a[i].bytes));
    }
    if (to - from > wanted) return false;
    lo = reinterpret_cast<const uint8_t*>(from);
    bytes = to - from;
    return true;
}

inline uint32_t highestIndex(const void* indices, size_t count, int indexBytes) {
    uint32_t top = 0;
    if (indexBytes == 2) { const uint16_t* p = static_cast<const uint16_t*>(indices); for (size_t i = 0; i < count; ++i) top = std::max<uint32_t>(top, p[i]); }
    else { const uint32_t* p = static_cast<const uint32_t*>(indices); for (size_t i = 0; i < count; ++i) top = std::max(top, p[i]); }
    return top;
}

}  // namespace glq
