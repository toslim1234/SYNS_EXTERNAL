//
// Chan.h
//
// Bounded byte-channel primitives used by the app <-> daemon transport.
//
// The transport itself is a pair of FIFOs that live inside the app private
// directory (mode 0700, owner = app uid). A FIFO has no entry in
// /proc/net/unix, which is the one place a non-root process (the game and its
// anti-cheat) could previously see the old abstract socket name.
//
// Every read/write here has a timeout so a dead or frozen peer can never hang
// the caller forever. Reads distinguish "peer closed" (0) from "timeout" (-2),
// because the daemon uses the first one to decide it should exit.
//

#ifndef PM_CHAN_H
#define PM_CHAN_H

#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

// Opens the reading end of a FIFO. Never blocks: O_NONBLOCK works even when no
// writer is connected yet.
static inline int pmOpenReadEnd(const char *path) {
    return open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
}

// Opens the writing end of a FIFO. O_WRONLY blocks until a reader exists, so
// the open is done non-blocking in a bounded retry loop and then switched back
// to blocking mode for normal traffic.
static inline int pmOpenWriteEnd(const char *path, int timeoutMs) {
    const int stepMs = 20;
    int waited = 0;

    for (;;) {
        int fd = open(path, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) {
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
            return fd;
        }
        if (errno != ENXIO && errno != EINTR) return -1;
        if (timeoutMs >= 0 && waited >= timeoutMs) return -1;
        usleep(stepMs * 1000);
        waited += stepMs;
    }
}

// Returns bytes read (>0), 0 if the peer closed the channel, -1 on error or
// -2 on timeout.
static inline int pmReadFull(int fd, void *buf, size_t len, int timeoutMs) {
    unsigned char *p = (unsigned char *) buf;
    size_t total = 0;

    if (fd < 0) return -1;

    while (total < len) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int r;
        do {
            r = poll(&pfd, 1, timeoutMs);
        } while (r < 0 && errno == EINTR);

        if (r == 0) return -2;
        if (r < 0) return -1;

        if (pfd.revents & POLLIN) {
            ssize_t n = read(fd, p + total, len - total);
            if (n == 0) return 0;
            if (n < 0) {
                if (errno == EINTR || errno == EAGAIN) continue;
                return -1;
            }
            total += (size_t) n;
            continue;
        }

        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) return 0;
    }

    return (int) total;
}

// Returns bytes written, -1 on error (including EPIPE) or -2 on timeout.
static inline int pmWriteFull(int fd, const void *buf, size_t len, int timeoutMs) {
    const unsigned char *p = (const unsigned char *) buf;
    size_t total = 0;

    if (fd < 0) return -1;

    while (total < len) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLOUT;
        pfd.revents = 0;

        int r;
        do {
            r = poll(&pfd, 1, timeoutMs);
        } while (r < 0 && errno == EINTR);

        if (r == 0) return -2;
        if (r < 0) return -1;
        if (!(pfd.revents & POLLOUT)) return -1;

        ssize_t n = write(fd, p + total, len - total);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return -1;
        }
        total += (size_t) n;
    }

    return (int) total;
}

#endif // PM_CHAN_H
