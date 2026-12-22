#pragma once
// ReadFile of a loader thread. Guest threads take turns under the machine lock, and the city, the cars and the police
// speech load from the card while the player drives: a read that kept the lock stopped the game for as long as the
// card took (hitches of 60 to 130 ms in career mode). On Windows the read blocks only its own thread, so here too.
// Nothing translated runs on this thread meanwhile, and taking the lock again orders the data before whoever is told
// about it.
#include <cerrno>
#include <unistd.h>

template <class Machine> ssize_t readWithoutMachine(Machine& machine, int fd, void* out, size_t bytes) {
    const unsigned held = machine.releaseAll();
    ssize_t n;
    do { n = ::read(fd, out, bytes); } while (n < 0 && errno == EINTR);
    const int error = errno;
    machine.reacquire(held);
    errno = error;
    return n;
}
