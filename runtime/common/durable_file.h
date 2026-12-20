#pragma once
// Saves reach the card as soon as the game closes them, not when the system gets to it (up to half a minute later):
// a console that switches off in between would lose them.
#include <fcntl.h>
#include <unistd.h>
#include <thread>

inline bool openForWriting(int fd) {
    const int flags = fd < 0 ? -1 : ::fcntl(fd, F_GETFL);
    return flags >= 0 && (flags & O_ACCMODE) != O_RDONLY;
}
// The file's card and everything pending on it: the data, and the folder entries of a new file.
inline bool flushToCard(int fd) {
#if defined(__linux__) && !defined(__ANDROID__)
    return ::syncfs(fd) == 0;
#else
    return ::fsync(fd) == 0;
#endif
}
// Called before closing fd. On its own thread, because a slow card would stop the game for a moment.
inline void flushWrittenFile(int fd) {
    if (!openForWriting(fd)) return;
    const int copy = ::fcntl(fd, F_DUPFD_CLOEXEC, 0);
    if (copy < 0) { ::fsync(fd); return; }
    try { std::thread([copy] { flushToCard(copy); ::close(copy); }).detach(); }
    catch (...) { ::fsync(copy); ::close(copy); }
}
