/* Host selftest for Hardening.cpp. Not shipped in the APK.
 *
 * Proves on a real kernel:
 *   - ReadMem / WriteMem through the engine's fallback chain
 *   - PatchAob scanning an r-x private file mapping and writing to it
 *     (process_vm_writev must fail there; /proc/<pid>/mem must succeed)
 *   - duplicate-pattern handling with the skip index
 *   - Freeze / Thaw
 *   - thread-name spoof and clean-process anti-Frida result
 *   - firewall rule pipeline with the -w fallback
 *
 * Build and run: make test   (needs g++/clang++ and Linux; no NDK)
 */
#define _GNU_SOURCE 1
#include "Hardening.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } \
                           else { printf("ok  : " __VA_ARGS__); printf("\n"); } } while (0)

/* Signal delivery is asynchronous: poll for the stop/continue event instead of
 * assuming it is already queued when kill() returns. */
static int wait_job(const pid_t p, const int want_stop, const int ms)
{
    for (int t = 0; t < ms; t += 20) {
        int st = 0;
        pid_t w = waitpid(p, &st, WUNTRACED | WCONTINUED | WNOHANG);
        if (w == p) {
            if (want_stop && WIFSTOPPED(st)) return st;
            if (!want_stop && WIFCONTINUED(st)) return st;
        }
        usleep(20000);
    }
    return -1;
}

static char g_dir[256];

static const char *dirpath(char *out, size_t cap, const char *name)
{
    snprintf(out, cap, "%s/%s", g_dir, name);
    return out;
}

int main(void)
{
    const char *env = getenv("RXP_TEST_DIR");
    if (env && *env) {
        snprintf(g_dir, sizeof(g_dir), "%s", env);
        mkdir(g_dir, 0755);
    } else {
        snprintf(g_dir, sizeof(g_dir), "/tmp/rxp-selftest-XXXXXX");
        if (!mkdtemp(g_dir)) { perror("mkdtemp"); return 2; }
    }
    printf("test dir: %s\n", g_dir);

    /* The observable fallbacks (/proc/<pid>/mem, ptrace) are opt-in since the
     * anti-detection pass, and Init() is where the switches are resolved. The
     * r-x patch below needs the mem file path, so enable both here. */
    setenv("RXP_MEMFILE", "1", 1);
    setenv("RXP_PTRACE", "1", 1);
    rxp::Init(g_dir);

    char sfile[512], sbin[512], sipt[512], slog[512], srules[512];
    dirpath(sfile, sizeof(sfile), "rxptest.bin");
    dirpath(sbin, sizeof(sbin), "fakebin");
    mkdir(sbin, 0755);
    dirpath(sipt, sizeof(sipt), "fakebin/iptables");
    dirpath(slog, sizeof(slog), "ipt.log");
    dirpath(srules, sizeof(srules), "rules.txt");

    int fd = open(sfile, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror("open"); return 2; }
    unsigned char page[4096];
    memset(page, 0x41, sizeof(page));
    static const unsigned char kMarker[8]  = { 0xDE, 0xAD, 0xBE, 0xEF, 0x90, 0x90, 0x90, 0x90 };
    static const unsigned char kMarker2[8] = { 0xCA, 0xFE, 0xBA, 0xBE, 0x11, 0x22, 0x33, 0x44 };
    memcpy(page + 0x100, kMarker, sizeof(kMarker));
    memcpy(page + 0x200, kMarker2, sizeof(kMarker2));
    memcpy(page + 0x280, kMarker2, sizeof(kMarker2));
    if (write(fd, page, sizeof(page)) != (ssize_t)sizeof(page)) { perror("write"); return 2; }
    close(fd);

    int pfd[2];
    if (pipe(pfd) != 0) { perror("pipe"); return 2; }

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 2; }
    if (pid == 0) {
        close(pfd[0]);

        unsigned char *heap = (unsigned char *)malloc(256);
        memset(heap, 0x11, 256);

        int f = open(sfile, O_RDONLY);
        if (f < 0) _exit(1);
        void *code = mmap(NULL, 4096, PROT_READ | PROT_EXEC, MAP_PRIVATE, f, 0);
        close(f);
        if (code == MAP_FAILED) _exit(2);

        struct { unsigned long heap; unsigned long code; } a =
            { (unsigned long)heap, (unsigned long)code };
        if (write(pfd[1], &a, sizeof(a)) != (ssize_t)sizeof(a)) _exit(3);
        close(pfd[1]);

        for (int i = 0; i < 300; i++) usleep(100000);
        _exit(0);
    }

    close(pfd[1]);
    struct { unsigned long heap; unsigned long code; } a;
    if (read(pfd[0], &a, sizeof(a)) != (ssize_t)sizeof(a)) {
        perror("read pipe");
        kill(pid, SIGKILL);
        return 2;
    }
    close(pfd[0]);
    printf("child pid=%d heap=0x%lx code=0x%lx\n", pid, a.heap, a.code);

    /* 1. ReadMem */
    unsigned char buf[16] = {0};
    int r = rxp::ReadMem(pid, a.heap, buf, 8);
    CHECK(r == 0 && buf[0] == 0x11 && buf[7] == 0x11, "ReadMem heap -> %d %02x", r, buf[0]);

    /* 2. WriteMem + read-back */
    unsigned char val[4] = { 0xEF, 0xBE, 0xAD, 0xDE };
    r = rxp::WriteMem(pid, a.heap + 8, val, 4);
    memset(buf, 0, sizeof(buf));
    int r2 = rxp::ReadMem(pid, a.heap + 8, buf, 4);
    CHECK(r == 0 && r2 == 0 && memcmp(buf, val, 4) == 0,
          "WriteMem heap -> %d, verify %d", r, r2);

    /* 3. PatchAob into the r-x mapping (the real device case). */
    unsigned char patch[2] = { 0xCC, 0xCC };
    r = rxp::PatchAob(pid, "rxptest.bin", "DE AD BE EF 90 ?? 90 90", 2, patch, 2, "selftest");
    memset(buf, 0, sizeof(buf));
    r2 = rxp::ReadMem(pid, a.code + 0x102, buf, 2);
    CHECK(r == 0 && r2 == 0 && buf[0] == 0xCC && buf[1] == 0xCC,
          "PatchAob r-x mapping -> %d, verify %d %02x%02x", r, r2, buf[0], buf[1]);

    /* 4. AOB that is not there must fail, not write somewhere random. */
    r = rxp::PatchAob(pid, "rxptest.bin", "12 34 56 78 9A BC DE F0", 0, patch, 2, "absent");
    CHECK(r != 0, "PatchAob absent pattern rejected -> %d", r);

    /* 4b. Duplicate pattern: skip=1 must patch the second site only. */
    unsigned char patch2[2] = { 0xEE, 0xFF };
    r = rxp::PatchAobN(pid, "rxptest.bin", "CA FE BA BE 11 22 33 44", 0,
                       patch2, 2, "selftest-skip", 1);
    unsigned char m1[2] = {0}, m2[2] = {0};
    int q1 = rxp::ReadMem(pid, a.code + 0x200, m1, 2);
    int q2 = rxp::ReadMem(pid, a.code + 0x280, m2, 2);
    CHECK(r == 0 && q1 == 0 && q2 == 0 &&
          m1[0] == 0xCA && m1[1] == 0xFE && m2[0] == 0xEE && m2[1] == 0xFF,
          "PatchAobN skip=1 -> %d, first=%02x%02x second=%02x%02x",
          r, m1[0], m1[1], m2[0], m2[1]);
    r = rxp::PatchAobN(pid, "rxptest.bin", "CA FE BA BE 11 22 33 44", 0,
                       patch2, 2, "skip-out-of-range", 9);
    CHECK(r != 0, "PatchAobN skip out of range rejected -> %d", r);

    /* 5. Freeze/Thaw. This sandbox's /proc/<pid>/stat keeps reporting S for a
     * job-control stop, so verify the stop/continue events via waitpid. */
    r = rxp::Freeze(pid, true);
    int wst = wait_job(pid, 1, 2000);
    CHECK(r == 0 && wst >= 0 && WIFSTOPPED(wst) && WSTOPSIG(wst) == SIGSTOP,
          "Freeze -> %d, stopped=%d sig=%d", r, wst >= 0,
          (wst >= 0 && WIFSTOPPED(wst)) ? WSTOPSIG(wst) : -1);

    r = rxp::Freeze(pid, false);
    wst = wait_job(pid, 0, 2000);
    CHECK(r == 0 && wst >= 0 && WIFCONTINUED(wst),
          "Thaw -> %d, continued=%d", r, wst >= 0);

    /* 6. Thread-name spoof. */
    rxp::Init(g_dir);
    char comm[64] = {0};
    int cf = open("/proc/self/comm", O_RDONLY);
    if (cf >= 0) { (void)!read(cf, comm, sizeof(comm) - 1); close(cf); }
    rxp::SpoofThreadNames();
    char comm2[64] = {0};
    cf = open("/proc/self/comm", O_RDONLY);
    if (cf >= 0) { (void)!read(cf, comm2, sizeof(comm2) - 1); close(cf); }
    char *nl = strchr(comm2, '\n');
    if (nl) *nl = 0;
    CHECK(comm2[0] && strcmp(comm, comm2) != 0, "SpoofThreadNames '%s' -> '%s'",
          comm, comm2);

    /* 7. Anti-frida on a clean process. */
    CHECK(rxp::AntiFridaHits() == 0, "AntiFridaHits clean process");

    /* 8. Firewall pipeline against a fake iptables. The fake rejects "-w", so
     * this also proves the no-lock fallback and the OUTPUT jump insertion. */
    FILE *f = fopen(sipt, "w");
    if (f) {
        fprintf(f, "#!/bin/sh\n");
        fprintf(f, "echo \"$@\" >> \"$RXP_IPT_LOG\"\n");
        fprintf(f, "case \"$1\" in -w) exit 1;; -C) exit 1;; esac\n");
        fprintf(f, "exit 0\n");
        fclose(f);
        chmod(sipt, 0755);
    }
    unlink(slog);
    setenv("RXP_IPTABLES", sipt, 1);
    setenv("RXP_IPT_LOG", slog, 1);

    f = fopen(srules, "w");
    if (f) {
        fprintf(f, "-w -A REAPER_OUT -d 100067.connect.garena.com -p tcp --dport 443 -j REJECT\n");
        fprintf(f, "-w -A REAPER_OUT -d 1.2.3.4 -p udp --dport 53 -j DROP\n");
        fclose(f);
    }
    r = rxp::ApplyFirewall(srules);
    char lg[8192] = {0};
    int lf = open(slog, O_RDONLY);
    if (lf >= 0) { (void)!read(lf, lg, sizeof(lg) - 1); close(lf); }
    CHECK(r == 0, "ApplyFirewall -> %d", r);
    CHECK(strstr(lg, "-N REAPER_OUT") && strstr(lg, "-F REAPER_OUT"),
          "firewall table create/flush issued");
    CHECK(strstr(lg, "-A REAPER_OUT -d 100067.connect.garena.com") &&
          strstr(lg, "-A REAPER_OUT -d 1.2.3.4"),
          "both rules applied without the -w prefix");
    CHECK(strstr(lg, "-I OUTPUT 1 -j REAPER_OUT") != NULL,
          "OUTPUT jump inserted");
    CHECK(!strstr(lg, "-w -A"), "no -w survived into rule invocations");

    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    unlink(sfile);
    unlink(sipt);
    unlink(slog);
    unlink(srules);
    rmdir(sbin);
    if (!env) rmdir(g_dir);

    printf(fails ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", fails);
    return fails ? 1 : 0;
}
