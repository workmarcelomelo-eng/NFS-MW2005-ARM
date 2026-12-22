// runtime/common/unlocked_read.h: a loader thread's file read must not hold the guest machine.
#include "mini_test.h"
#include "unlocked_read.h"
#include <cerrno>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#include <unistd.h>

// The part of guest_runtime.cpp's MachineMutex the read uses.
struct Machine {
    std::timed_mutex m; unsigned depth = 0;
    void lock() { m.lock(); depth = 2; }              // taken twice, as inside a nested runtime call
    unsigned releaseAll() { const unsigned d = depth; if (d) { depth = 0; m.unlock(); } return d; }
    void reacquire(unsigned d) { if (d) { m.lock(); depth = d; } }
};

MINI_TEST(UnlockedRead, AnotherThreadRunsWhileTheReadWaits) {
    int fd[2]; EXPECT_EQ(pipe(fd), 0);
    Machine machine; machine.lock();
    bool other = false;
    std::thread game([&] {                            // needs the machine before it lets the read finish
        other = machine.m.try_lock_for(std::chrono::seconds(2));
        if (other) machine.m.unlock();
        EXPECT_EQ(static_cast<int>(write(fd[1], "city", 4)), 4);
    });
    char b[4];
    EXPECT_EQ(static_cast<int>(readWithoutMachine(machine, fd[0], b, 4)), 4);
    EXPECT_TRUE(!std::memcmp(b, "city", 4));
    EXPECT_EQ(machine.depth, 2u);                     // held again, as deep as before
    game.join();
    EXPECT_TRUE(other);
    machine.releaseAll(); close(fd[0]); close(fd[1]);
}
MINI_TEST(UnlockedRead, ErrorIsKeptAcrossTheLock) {
    Machine machine; machine.lock();
    char b[1];
    EXPECT_EQ(static_cast<int>(readWithoutMachine(machine, -1, b, 1)), -1);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(machine.depth, 2u);
    machine.releaseAll();
}
MINI_TEST_MAIN()
