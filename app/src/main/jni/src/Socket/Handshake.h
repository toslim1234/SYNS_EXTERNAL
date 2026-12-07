//
// Handshake.h
//
// Rendezvous between the app process and the root daemon.
//
// The original build used a single fixed abstract unix socket name. Abstract
// socket names are listed in /proc/net/unix, which is world readable, so any
// process (including the game's anti-cheat) could see the cheat's channel.
//
// Now the channel is a pair of FIFOs inside the app private directory
// (/data/data/<pkg>/files, mode 0700, owner = app uid). A FIFO leaves no entry
// in /proc/net/unix, and a non-root process cannot open anything in that
// directory at all. The daemon still gets a one-shot capability token, written
// by the client into the same directory, and the client must echo it over the
// channel before the daemon serves a single request.
//

#ifndef PM_HANDSHAKE_H
#define PM_HANDSHAKE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

// Channel file names are stored XOR-encoded and decoded on first use, so the
// fixed strings are not present as plaintext in the shipped binaries.
static inline void pmDecodeName(const unsigned char *enc, size_t n, char *out) {
    // volatile keeps the optimiser from constant-folding the XOR and putting
    // the plaintext names back into .rodata.
    volatile unsigned char key = 0x5A;
    for (size_t i = 0; i < n; ++i) out[i] = (char)(enc[i] ^ key);
    out[n] = '\0';
}

// One-shot capability file inside the app private files dir.
static inline const char *pmRendezvousName() {
    static char buf[8]; static bool done = false;
    if (!done) {
        static const unsigned char e[] = {0x74, 0x29, 0x3E, 0x2E};
        pmDecodeName(e, sizeof(e), buf); done = true;
    }
    return buf;
}

// Channel file names. Both live next to the daemon binary in the app private
// files dir, so they share its 0700 directory protection.
static inline const char *pmChanInName() {   // app -> daemon
    static char buf[8]; static bool done = false;
    if (!done) {
        static const unsigned char e[] = {0x74, 0x29, 0x3E, 0x33};
        pmDecodeName(e, sizeof(e), buf); done = true;
    }
    return buf;
}

static inline const char *pmChanOutName() {  // daemon -> app
    static char buf[8]; static bool done = false;
    if (!done) {
        static const unsigned char e[] = {0x74, 0x29, 0x3E, 0x35};
        pmDecodeName(e, sizeof(e), buf); done = true;
    }
    return buf;
}

static inline bool pmIsHex(const char *s, size_t len) {
    if (!s || strlen(s) != len) return false;
    for (size_t i = 0; i < len; ++i) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

// Directory that contains the running executable. The daemon unlinks its own
// binary at startup, and Linux appends " (deleted)" to the readlink result;
// that suffix contains no '/', so trimming at the last '/' still yields the
// app files dir.
static inline bool pmSelfDir(char *out, size_t outLen) {
    // After a memfd re-exec /proc/self/exe is "/memfd:jit-cache (deleted)" and
    // has no directory to derive, so ReexecFromMemfd publishes the real one
    // before the exec. The daemon runs as root, so nothing but root or itself
    // can read this environment entry.
    const char *env = getenv("RXP_DIR");
    if (env && env[0] == '/' && strlen(env) < outLen) {
        snprintf(out, outLen, "%s", env);
        return true;
    }

    char exe[512];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return false;
    exe[n] = '\0';
    char *slash = strrchr(exe, '/');
    if (!slash) return false;
    *slash = '\0';
    if (exe[0] == '\0' || strlen(exe) >= outLen) return false;
    snprintf(out, outLen, "%s", exe);
    return true;
}

// Private files dir of the calling app process. /proc/self/cmdline holds the
// package name for a normal Android app process, so this keeps working even
// if the package is renamed later.
static inline bool pmAppFilesDir(char *out, size_t outLen) {
    char pkg[128];
    memset(pkg, 0, sizeof(pkg));

    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t n = read(fd, pkg, sizeof(pkg) - 1);
        close(fd);
        if (n > 0) pkg[n] = '\0';
    }

    if (pkg[0] != '\0' && strchr(pkg, '.') && !strchr(pkg, '/')) {
        int w = snprintf(out, outLen, "/data/data/%s/files", pkg);
        if (w > 0 && (size_t) w < outLen) return true;
    }

    // Fallback: derive the package from a mapped path such as
    // /data/app/<pkg>-<hash>/base.apk
    fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char block[4096];
    ssize_t got = read(fd, block, sizeof(block) - 1);
    close(fd);
    if (got <= 0) return false;
    block[got] = '\0';

    const char *mark = strstr(block, "/data/app/");
    if (!mark) return false;
    mark += strlen("/data/app/");
    const char *dash = strchr(mark, '-');
    if (!dash) return false;
    size_t len = (size_t) (dash - mark);
    if (len == 0 || len >= sizeof(pkg)) return false;
    memcpy(pkg, mark, len);
    pkg[len] = '\0';
    if (!strchr(pkg, '.')) return false;

    int w = snprintf(out, outLen, "/data/data/%s/files", pkg);
    return w > 0 && (size_t) w < outLen;
}

static inline bool pmTokenPath(char *out, size_t outLen, const char *dir) {
    int w = snprintf(out, outLen, "%s/%s", dir, pmRendezvousName());
    return w > 0 && (size_t) w < outLen;
}

// Fills both channel paths for a directory.
static inline bool pmChannelPaths(const char *dir, char *inPath, char *outPath, size_t len) {
    int a = snprintf(inPath, len, "%s/%s", dir, pmChanInName());
    int b = snprintf(outPath, len, "%s/%s", dir, pmChanOutName());
    return a > 0 && (size_t) a < len && b > 0 && (size_t) b < len;
}

// 16 random bytes rendered as 32 lowercase hex chars + NUL.
static inline bool pmRandomToken(char *out) {
    unsigned char raw[16];
    size_t got = 0;
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    while (got < sizeof(raw)) {
        ssize_t n = read(fd, raw + got, sizeof(raw) - got);
        if (n <= 0) {
            close(fd);
            return false;
        }
        got += (size_t) n;
    }
    close(fd);
    static const char *hex = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(raw); ++i) {
        out[i * 2] = hex[raw[i] >> 4];
        out[i * 2 + 1] = hex[raw[i] & 0x0f];
    }
    out[32] = '\0';
    return true;
}

// Client side: publish the token into its own private dir (mode 0600).
static inline bool pmWriteToken(const char *dir, const char *token) {
    char path[512];
    if (!pmTokenPath(path, sizeof(path), dir)) return false;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    size_t len = strlen(token);
    ssize_t n = write(fd, token, len);
    close(fd);
    return n == (ssize_t) len;
}

// Daemon side: 0 = token available, -1 = not written yet / malformed.
static inline int pmReadToken(const char *dir, char *out) {
    char path[512];
    if (!pmTokenPath(path, sizeof(path), dir)) return -1;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char buf[64];
    memset(buf, 0, sizeof(buf));
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return -1;
    char *end = strpbrk(buf, "\r\n");
    if (end) *end = '\0';
    if (!pmIsHex(buf, 32)) return -1;
    memcpy(out, buf, 33);
    return 0;
}

static inline void pmRemoveToken(const char *dir) {
    char path[512];
    if (pmTokenPath(path, sizeof(path), dir)) unlink(path);
}

#endif // PM_HANDSHAKE_H
