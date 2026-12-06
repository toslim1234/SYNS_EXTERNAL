/*
 * Hardening.cpp - runtime layer for the sysmon daemon.
 *
 * Implements the mechanisms recovered from REAPERX-GODMODE's GARENARANDI
 * payload: name spoofing, anti-frida checks, anonymous memfd re-exec,
 * process freeze, the REAPER_OUT firewall and a real cross-process memory
 * engine with /proc/<pid>/mem and ptrace fallbacks (process_vm_writev cannot
 * write read-only code pages, which is required for AOB patches).
 *
 * All features are opt-in through <cfgdir>/rxp.conf. Nothing here fakes a
 * Free Fire offset: patch lines come from <cfgdir>/patches.txt.
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#include "Hardening.h"

#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <string>
#include <vector>

#if defined(RXP_HOST_BUILD)
#  include <stdarg.h>
static void host_log(const char *tag, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[%s] ", tag);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}
#  ifndef ANDROID_LOG_INFO
#    define ANDROID_LOG_INFO 4
#  endif
#  define __android_log_print(prio, tag, ...) host_log(tag, __VA_ARGS__)
#else
#  include <android/log.h>
#endif

#ifndef __WALL
#  define __WALL 0x40000000
#endif

#if defined(__aarch64__)
#  ifndef RXP_SYS_PVM_READ
#    define RXP_SYS_PVM_READ  270
#    define RXP_SYS_PVM_WRITE 271
#  endif
#elif defined(__x86_64__) && defined(RXP_HOST_BUILD)
/* Host selftest only. The shipped ABI is arm64-v8a. */
#  define RXP_SYS_PVM_READ  310
#  define RXP_SYS_PVM_WRITE 311
#endif
#ifndef __NR_memfd_create
#  define __NR_memfd_create 279
#endif

#ifndef PR_SET_DUMPABLE
#  define PR_SET_DUMPABLE 4
#endif
#ifndef PR_SET_NO_NEW_PRIVS
#  define PR_SET_NO_NEW_PRIVS 38
#endif

#define TAG "RXP"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

extern char **environ;

namespace rxp {

namespace {

const char *kSpoofNames[] = {
    "qmi-proxy", "cnss-daemon", "lowi-server", "time_daemon", "thermal-engine",
    "irqbalance", "pd-mapper", "qmuxd", "sensors.ssc", "tlc_server",
    "mnld", "mtk_agpsd", "aguard", "perfd", "qseecomd", "diag_mdlog",
    "mdtpd", "qlogd", "slim_daemon", "mm-qcamera-daemon", "btnvtool",
    "wcnss_service", "subsystem_ramdump", "ssr_diag", "gpsd", "mcd",
    "dex2oat", "logcat", "sh", "kworker/u8:1",
};

const char *kFridaNeedles[] = {
    "frida", "gum-js", "gum-js-loop", "gadget", "linjector", "gptrace",
    "pool-frida", "objc-inject", "xposed", "lspatch", "zygisk", "riru",
    "magisk", "supersu", "lldb", "radare", nullptr,
};

#include "HardeningRules.inc"

std::string g_cfgdir;
std::string g_log_path;
char g_cfg_keys[24][32];
int  g_cfg_vals[24];
int  g_cfg_count;

struct Map {
    uint64_t start, end, off;
    char perms[5];
    char path[512];
};

struct Mem {
    pid_t pid;
    int   fd;
    bool  attached;
};

struct Pat {
    uint8_t bytes[512];
    uint8_t mask[512];
    size_t  len;
};

void append_log_file(const char *line)
{
    if (g_log_path.empty()) return;
    /* Open/append/close per line: fork-safe, no fd to inherit, and the app can
     * unlink the file while the daemon keeps running. */
    int fd = open(g_log_path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) return;
    size_t left = strlen(line);
    const char *p = line;
    while (left > 0) {
        ssize_t w = write(fd, p, left);
        if (w < 0) {
            if (errno == EINTR) continue;
            break;
        }
        p += w;
        left -= (size_t)w;
    }
    close(fd);
}

void logf(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Log("%s", buf);
}

char *read_text(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return nullptr;
    size_t cap = 4096, used = 0;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size > 0) cap = (size_t)st.st_size + 1;
    if (cap > 8u * 1024u * 1024u) cap = 8u * 1024u * 1024u;
    char *buf = (char *)malloc(cap + 1);
    if (!buf) { close(fd); return nullptr; }
    for (;;) {
        if (used == cap) {
            size_t ncap = cap * 2;
            char *nb = (char *)realloc(buf, ncap + 1);
            if (!nb) { free(buf); close(fd); return nullptr; }
            buf = nb; cap = ncap;
        }
        ssize_t r = read(fd, buf + used, cap - used);
        if (r < 0) {
            if (errno == EINTR) continue;
            free(buf); close(fd); return nullptr;
        }
        if (r == 0) break;
        used += (size_t)r;
    }
    close(fd);
    buf[used] = 0;
    return buf;
}

void trim(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r' || s[n-1] == '\n'))
        s[--n] = 0;
}

bool alive(pid_t pid)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d", (int)pid);
    return access(path, F_OK) == 0;
}

int read_small(const char *path, char *buf, size_t cap)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t r = read(fd, buf, cap - 1);
    close(fd);
    if (r < 0) return -1;
    buf[r] = 0;
    trim(buf);
    return 0;
}

int load_maps(pid_t pid, std::vector<Map> &out)
{
    out.clear();
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/maps", (int)pid);
    char *text = read_text(path);
    if (!text) return -1;

    char *save = nullptr;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
        Map m;
        memset(&m, 0, sizeof(m));
        unsigned long long s = 0, e = 0, off = 0, ino = 0;
        char perms[8] = {0}, dev[32] = {0}, p[512] = {0};
        int got = sscanf(line, "%llx-%llx %7s %llx %31s %llu %511[^\n]",
                         &s, &e, perms, &off, dev, &ino, p);
        if (got < 6) continue;
        m.start = s; m.end = e; m.off = off;
        memcpy(m.perms, perms, 4);
        if (got >= 7) {
            char *q = p;
            while (*q == ' ' || *q == '\t') q++;
            snprintf(m.path, sizeof(m.path), "%s", q);
        }
        out.push_back(m);
    }
    free(text);
    return 0;
}

bool module_base(pid_t pid, const char *module, Map *base)
{
    std::vector<Map> maps;
    if (load_maps(pid, maps) != 0) return false;
    for (const Map &m : maps) {
        if (!strstr(m.path, module)) continue;
        if (m.off != 0) continue;
        if (base) *base = m;
        return true;
    }
    for (const Map &m : maps) {
        if (!strstr(m.path, module)) continue;
        if (base) *base = m;
        return true;
    }
    return false;
}

ssize_t vm_read_all(pid_t pid, uint64_t addr, void *buf, size_t n)
{
#ifdef RXP_SYS_PVM_READ
    size_t done = 0;
    while (done < n) {
        struct iovec l = { (uint8_t *)buf + done, n - done };
        struct iovec r = { (void *)(uintptr_t)(addr + done), n - done };
        ssize_t k = syscall(RXP_SYS_PVM_READ, pid, &l, 1, &r, 1, 0);
        if (k < 0) {
            if (errno == EINTR) continue;
            return done ? (ssize_t)done : -1;
        }
        if (k == 0) return done ? (ssize_t)done : -1;
        done += (size_t)k;
    }
    return (ssize_t)done;
#else
    (void)pid; (void)addr; (void)buf; (void)n;
    return -1;
#endif
}

ssize_t vm_write_all(pid_t pid, uint64_t addr, const void *buf, size_t n)
{
#ifdef RXP_SYS_PVM_WRITE
    size_t done = 0;
    while (done < n) {
        struct iovec l = { (void *)((uint8_t *)buf + done), n - done };
        struct iovec r = { (void *)(uintptr_t)(addr + done), n - done };
        ssize_t k = syscall(RXP_SYS_PVM_WRITE, pid, &l, 1, &r, 1, 0);
        if (k < 0) {
            if (errno == EINTR) continue;
            return done ? (ssize_t)done : -1;
        }
        if (k == 0) return done ? (ssize_t)done : -1;
        done += (size_t)k;
    }
    return (ssize_t)done;
#else
    (void)pid; (void)addr; (void)buf; (void)n;
    return -1;
#endif
}

ssize_t file_read_all(int fd, uint64_t addr, void *buf, size_t n)
{
    size_t done = 0;
    while (done < n) {
        ssize_t k = pread(fd, (uint8_t *)buf + done, n - done, (off_t)(addr + done));
        if (k < 0) {
            if (errno == EINTR) continue;
            return done ? (ssize_t)done : -1;
        }
        if (k == 0) return done ? (ssize_t)done : -1;
        done += (size_t)k;
    }
    return (ssize_t)done;
}

ssize_t file_write_all(int fd, uint64_t addr, const void *buf, size_t n)
{
    size_t done = 0;
    while (done < n) {
        ssize_t k = pwrite(fd, (const uint8_t *)buf + done, n - done, (off_t)(addr + done));
        if (k < 0) {
            if (errno == EINTR) continue;
            return done ? (ssize_t)done : -1;
        }
        if (k == 0) return done ? (ssize_t)done : -1;
        done += (size_t)k;
    }
    return (ssize_t)done;
}

int ptrace_attach(pid_t pid)
{
    int st = 0;
#ifdef PTRACE_SEIZE
    if (ptrace(PTRACE_SEIZE, pid, nullptr, nullptr) == 0) {
        if (ptrace(PTRACE_INTERRUPT, pid, nullptr, nullptr) == 0) {
            waitpid(pid, &st, __WALL);
            return 0;
        }
        ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
    }
#endif
    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) == 0) {
        waitpid(pid, &st, __WALL);
        return 0;
    }
    return -1;
}

ssize_t ptrace_peek(pid_t pid, uint64_t addr, void *buf, size_t n)
{
    size_t done = 0;
    uint8_t *out = (uint8_t *)buf;
    while (done < n) {
        uint64_t cur = addr + done;
        uint64_t aligned = cur & ~7ULL;
        size_t off = (size_t)(cur - aligned);
        errno = 0;
        long word = ptrace(PTRACE_PEEKDATA, pid, (void *)(uintptr_t)aligned, nullptr);
        if (word == -1 && errno) return done ? (ssize_t)done : -1;
        size_t take = 8 - off;
        if (take > n - done) take = n - done;
        memcpy(out + done, (uint8_t *)&word + off, take);
        done += take;
    }
    return (ssize_t)done;
}

ssize_t ptrace_poke(pid_t pid, uint64_t addr, const void *buf, size_t n)
{
    size_t done = 0;
    const uint8_t *in = (const uint8_t *)buf;
    while (done < n) {
        uint64_t cur = addr + done;
        uint64_t aligned = cur & ~7ULL;
        size_t off = (size_t)(cur - aligned);
        errno = 0;
        long word = ptrace(PTRACE_PEEKDATA, pid, (void *)(uintptr_t)aligned, nullptr);
        if (word == -1 && errno) return done ? (ssize_t)done : -1;
        size_t take = 8 - off;
        if (take > n - done) take = n - done;
        memcpy((uint8_t *)&word + off, in + done, take);
        if (ptrace(PTRACE_POKEDATA, pid, (void *)(uintptr_t)aligned,
                   (void *)(uintptr_t)word) != 0)
            return done ? (ssize_t)done : -1;
        done += take;
    }
    return (ssize_t)done;
}

void mem_open(Mem &m, pid_t pid)
{
    m.pid = pid;
    m.fd = -1;
    m.attached = false;
}

void mem_close(Mem &m)
{
    if (m.fd >= 0) close(m.fd);
    if (m.attached) ptrace(PTRACE_DETACH, m.pid, nullptr, nullptr);
    m.fd = -1;
    m.attached = false;
}

ssize_t mem_read(Mem &m, uint64_t addr, void *buf, size_t n)
{
    ssize_t r = vm_read_all(m.pid, addr, buf, n);
    if (r == (ssize_t)n) return r;

    if (m.fd < 0) {
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/mem", (int)m.pid);
        m.fd = open(path, O_RDONLY | O_CLOEXEC);
    }
    if (m.fd >= 0) {
        r = file_read_all(m.fd, addr, buf, n);
        if (r == (ssize_t)n) return r;
    }

    if (!m.attached) {
        if (ptrace_attach(m.pid) != 0) return -1;
        m.attached = true;
    }
    return ptrace_peek(m.pid, addr, buf, n);
}

ssize_t mem_write(Mem &m, uint64_t addr, const void *buf, size_t n)
{
    ssize_t r = vm_write_all(m.pid, addr, buf, n);
    if (r == (ssize_t)n) return r;

    if (m.fd < 0) {
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/mem", (int)m.pid);
        m.fd = open(path, O_RDWR | O_CLOEXEC);
    }
    if (m.fd >= 0) {
        r = file_write_all(m.fd, addr, buf, n);
        if (r == (ssize_t)n) return r;
    }

    if (!m.attached) {
        if (ptrace_attach(m.pid) != 0) return -1;
        m.attached = true;
    }
    return ptrace_poke(m.pid, addr, buf, n);
}

bool pat_parse(const char *s, Pat &p)
{
    memset(&p, 0, sizeof(p));
    size_t used = 0;
    int nib[2] = { -1, -1 };
    int nn = 0;

    /* One byte = two nibbles. -1 is a wildcard nibble, so "??" becomes a fully
     * unconstrained byte and "A?" only constrains the high nibble. A byte is
     * flushed on a separator so "9" is a high-nibble-only byte, matching the
     * scanmem notation the patch files use. */
    auto flush = [&]() -> bool {
        if (nn == 0) return true;
        if (used >= 512) return false;
        uint8_t b = 0, m = 0;
        if (nib[0] >= 0) { b |= (uint8_t)(nib[0] << 4); m |= 0xF0; }
        if (nn > 1 && nib[1] >= 0) { b |= (uint8_t)nib[1]; m |= 0x0F; }
        p.bytes[used] = b;
        p.mask[used] = m;
        used++;
        nib[0] = nib[1] = -1;
        nn = 0;
        return true;
    };

    for (; *s; s++) {
        char c = *s;
        if (c == ' ' || c == '\t' || c == ',' || c == ':') {
            if (!flush()) return false;
            continue;
        }
        int v;
        if (c == '?') v = -1;
        else if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return false;

        if (nn == 0) {
            nib[0] = v;
            nn = 1;
        } else {
            nib[1] = v;
            nn = 2;
            if (!flush()) return false;
        }
    }
    if (!flush()) return false;
    p.len = used;
    return used != 0;
}

size_t pat_scan(const uint8_t *buf, size_t n, const Pat &p)
{
    if (!p.len || n < p.len) return (size_t)-1;
    for (size_t i = 0; i + p.len <= n; i++) {
        size_t j = 0;
        for (; j < p.len; j++)
            if (p.mask[j] && buf[i + j] != p.bytes[j]) break;
        if (j == p.len) return i;
    }
    return (size_t)-1;
}

size_t collect_hits(Mem &m, const std::vector<Map> &maps, const char *module,
                    const Pat &pat, std::vector<uint64_t> &hits, size_t maxhits)
{
    const size_t CH = 1u << 20;
    uint8_t *buf = (uint8_t *)malloc(CH + pat.len + 16);
    if (!buf) return 0;

    hits.clear();
    for (const Map &mp : maps) {
        if (hits.size() >= maxhits) break;
        if (!strstr(mp.path, module)) continue;
        if (mp.perms[0] != 'r') continue;
        if (mp.end <= mp.start) continue;

        uint64_t pos = mp.start;
        size_t carry = 0;
        while (pos < mp.end && hits.size() < maxhits) {
            size_t want = CH;
            if (pos + want > mp.end) want = (size_t)(mp.end - pos);
            ssize_t r = mem_read(m, pos, buf + carry, want);
            if (r <= 0) break;
            size_t total = carry + (size_t)r;
            size_t off = 0;
            while (off + pat.len <= total && hits.size() < maxhits) {
                size_t o = pat_scan(buf + off, total - off, pat);
                if (o == (size_t)-1) break;
                hits.push_back(pos - carry + off + o);
                off += o + 1;
            }
            carry = total >= pat.len - 1 ? pat.len - 1 : total;
            memmove(buf, buf + total - carry, carry);
            pos += (uint64_t)r;
        }
    }
    free(buf);
    return hits.size();
}

int cfg_read_file(const char *dir)
{
    g_cfg_count = 0;
    if (!dir || !*dir) return 0;
    std::string path = std::string(dir) + "/rxp.conf";
    char *text = read_text(path.c_str());
    if (!text) return 0;

    char *save = nullptr;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
        trim(line);
        if (!*line || *line == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        trim(line);
        char *v = eq + 1;
        trim(v);
        if (g_cfg_count >= 24) break;
        snprintf(g_cfg_keys[g_cfg_count], sizeof(g_cfg_keys[0]), "%s", line);
        g_cfg_vals[g_cfg_count] = (int)strtol(v, nullptr, 0);
        g_cfg_count++;
    }
    free(text);
    return 0;
}

int run_argv(const std::vector<std::string> &args)
{
    if (args.empty()) return -1;
    std::vector<char *> av;
    for (const std::string &a : args) av.push_back(const_cast<char *>(a.c_str()));
    av.push_back(nullptr);

    pid_t p = fork();
    if (p < 0) return -1;
    if (p == 0) {
        /* execvp, not execv: the last-resort candidate is the bare name
         * "iptables" and execv does not search PATH. */
        execvp(av[0], av.data());
        _exit(127);
    }
    int st = 0;
    if (waitpid(p, &st, 0) < 0) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

const char *iptables_path()
{
    /* Explicit override first: lets the selftest and any non-standard vendor
     * layout point at a specific binary instead of guessing. */
    const char *env = getenv("RXP_IPTABLES");
    if (env && *env) return env;

    static const char *cand[] = {
        "/system/bin/iptables", "/system/xbin/iptables",
        "/vendor/bin/iptables", "/usr/bin/iptables", "/usr/sbin/iptables",
        nullptr
    };
    for (int i = 0; cand[i]; i++)
        if (access(cand[i], X_OK) == 0) return cand[i];
    return "iptables";
}

/* Android's iptables is built with xtables lock support (-w), but some vendor
 * images ship a 1.4.x binary without it. Probe once and drop the flag rather
 * than failing every rule. */
bool g_ipt_wait = true;

int ipt_raw(bool wait, const std::vector<std::string> &args)
{
    std::vector<std::string> full;
    full.push_back(iptables_path());
    if (wait) full.push_back("-w");
    for (const std::string &a : args) full.push_back(a);
    return run_argv(full);
}

int ipt(const std::vector<std::string> &args)
{
    return ipt_raw(g_ipt_wait, args);
}

void ipt_probe()
{
    static bool probed = false;
    if (probed) return;
    probed = true;
    if (ipt_raw(true, {"-L", "-n"}) == 0) return;
    if (ipt_raw(false, {"-L", "-n"}) == 0) {
        g_ipt_wait = false;
        logf("fw: iptables has no -w, continuing without it");
    }
}

std::vector<std::string> split_ws(const char *s)
{
    std::vector<std::string> out;
    const char *p = s;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        const char *st = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        out.push_back(std::string(st, (size_t)(p - st)));
    }
    return out;
}

int apply_rules(const char *rules_file)
{
    std::vector<std::string> lines;
    if (rules_file && *rules_file) {
        char *text = read_text(rules_file);
        if (text) {
            char *save = nullptr;
            for (char *l = strtok_r(text, "\n", &save); l; l = strtok_r(nullptr, "\n", &save)) {
                trim(l);
                if (*l && *l != '#') lines.push_back(l);
            }
            free(text);
        }
    }
    if (lines.empty()) {
        for (int i = 0; kBuiltinRules[i]; i++) lines.push_back(kBuiltinRules[i]);
    }
    if (lines.empty()) {
        logf("fw: no rules");
        return -1;
    }

    ipt_probe();
    ipt({"-N", "REAPER_OUT"});
    ipt({"-F", "REAPER_OUT"});

    int ok = 0;
    for (const std::string &line : lines) {
        std::vector<std::string> tok = split_ws(line.c_str());
        if (tok.empty()) continue;
        std::vector<std::string> args;
        for (size_t i = 0; i < tok.size(); i++) {
            if (i == 0 && tok[i] == "-w") continue;
            args.push_back(tok[i]);
        }
        if (ipt(args) == 0) ok++;
    }

    if (ipt({"-C", "OUTPUT", "-j", "REAPER_OUT"}) != 0)
        ipt({"-I", "OUTPUT", "1", "-j", "REAPER_OUT"});

    logf("fw: applied %d/%zu rules on REAPER_OUT", ok, lines.size());
    return ok == (int)lines.size() ? 0 : -1;
}

void *frida_watchdog(void *)
{
    int last = -1;
    for (;;) {
        sleep(3);
        int hits = AntiFridaHits();
        if (hits != last) {
            logf("anti-frida: hits=%d", hits);
            last = hits;
        }
        if (hits > 0 && CfgInt("frida_kill", 0)) {
            logf("anti-frida: kill requested, exiting");
            _exit(9);
        }
    }
    return nullptr;
}

} // namespace

void Log(const char *fmt, ...)
{
    char buf[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    /* Logcat line without a trailing newline, file line with one. */
    __android_log_print(ANDROID_LOG_INFO, TAG, "%s", buf);
    if (buf[0]) {
        size_t n = strlen(buf);
        if (n + 1 < sizeof(buf)) {
            buf[n++] = '\n';
            buf[n] = 0;
        }
    }
    append_log_file(buf);
}

void Init(const char *cfgdir)
{
    g_cfgdir = cfgdir ? cfgdir : "";
    if (!g_cfgdir.empty()) {
        g_log_path = g_cfgdir + "/daemon.log";
        /* Keep one previous run's worth of history: only rotate when the file
         * has grown past 1 MB. The app's CLEAR button unlinks it. */
        struct stat st;
        if (stat(g_log_path.c_str(), &st) == 0 && st.st_size > 1024 * 1024)
            truncate(g_log_path.c_str(), 0);
    }
    cfg_read_file(cfgdir);

    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);

    SpoofThreadNames();

    int oom = CfgInt("oom", -900);
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/oom_score_adj", (int)getpid());
    char val[16];
    snprintf(val, sizeof(val), "%d", oom);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd >= 0) { write(fd, val, strlen(val)); close(fd); }

    logf("init: cfg='%s' keys=%d oom=%d", g_cfgdir.c_str(), g_cfg_count, oom);

    /* The watchdog and the firewall are applied by main() after
     * HardenProcess() has forked: no threads before fork, and the rules are
     * installed once by the surviving process instead of twice. */
}

int CfgInt(const char *key, int def)
{
    if (!key) return def;
    char env[64];
    snprintf(env, sizeof(env), "RXP_%s", key);
    for (char *p = env; *p; p++) *p = (char)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p);
    const char *e = getenv(env);
    if (e && *e) return (int)strtol(e, nullptr, 0);
    for (int i = 0; i < g_cfg_count; i++)
        if (strcmp(g_cfg_keys[i], key) == 0) return g_cfg_vals[i];
    return def;
}

pid_t FindPidByPackage(const char *pkg)
{
    if (!pkg || !*pkg) return 0;
    DIR *d = opendir("/proc");
    if (!d) return 0;

    pid_t found = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char path[64], *cl = nullptr;
        snprintf(path, sizeof(path), "/proc/%s/cmdline", e->d_name);
        cl = read_text(path);
        if (!cl) continue;
        for (char *p = cl; *p; p++) if (*p == '\0') *p = ' ';
        trim(cl);
        bool hit = false;
        char *save = nullptr;
        for (char *t = strtok_r(cl, " ", &save); t; t = strtok_r(nullptr, " ", &save)) {
            if (strcmp(t, pkg) == 0) { hit = true; break; }
            const char *b = strrchr(t, '/');
            if (b && strcmp(b + 1, pkg) == 0) { hit = true; break; }
        }
        free(cl);
        if (hit) { found = (pid_t)strtol(e->d_name, nullptr, 10); break; }
    }
    closedir(d);
    return found;
}

int ReadMem(pid_t pid, uint64_t addr, void *buf, size_t n)
{
    Mem m; mem_open(m, pid);
    ssize_t r = mem_read(m, addr, buf, n);
    mem_close(m);
    return r == (ssize_t)n ? 0 : -1;
}

int WriteMem(pid_t pid, uint64_t addr, const void *buf, size_t n)
{
    Mem m; mem_open(m, pid);
    ssize_t r = mem_write(m, addr, buf, n);
    mem_close(m);
    return r == (ssize_t)n ? 0 : -1;
}

int WaitForModule(pid_t pid, const char *module, int timeout_ms)
{
    if (!module || !*module) return 0;
    for (int waited = 0; waited <= timeout_ms; waited += 200) {
        Map b;
        if (module_base(pid, module, &b)) return 0;
        if (!alive(pid)) return -1;
        usleep(200000);
    }
    return -1;
}

int Freeze(pid_t pid, bool on)
{
    if (pid <= 0) return -1;

    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cgroup", (int)pid);
    char *cg = read_text(path);
    if (cg) {
        char *save = nullptr;
        for (char *line = strtok_r(cg, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
            if (access("/sys/fs/cgroup/cgroup.controllers", F_OK) == 0) {
                if (strncmp(line, "0::", 3) != 0) continue;
                const char *p = line + 3;
                char file[512];
                snprintf(file, sizeof(file), "/sys/fs/cgroup%s/cgroup.freeze",
                         (*p == '/') ? p : "/");
                int fd = open(file, O_WRONLY | O_CLOEXEC);
                if (fd >= 0) {
                    ssize_t w = write(fd, on ? "1" : "0", 1);
                    close(fd);
                    if (w == 1) { free(cg); return 0; }
                }
            } else {
                char *fz = strstr(line, ":freezer:");
                if (!fz) continue;
                const char *p = fz + strlen(":freezer:");
                char file[512];
                snprintf(file, sizeof(file), "/sys/fs/cgroup/freezer%s/freezer.state",
                         (*p == '/') ? p : "/");
                int fd = open(file, O_WRONLY | O_CLOEXEC);
                if (fd >= 0) {
                    const char *v = on ? "FROZEN" : "THAWED";
                    ssize_t w = write(fd, v, strlen(v));
                    close(fd);
                    if (w == (ssize_t)strlen(v)) { free(cg); return 0; }
                }
            }
        }
        free(cg);
    }

    if (kill(pid, on ? SIGSTOP : SIGCONT) == 0) return 0;
    return -1;
}

int ApplyFirewall(const char *rules_file)
{
    return apply_rules(rules_file);
}

void ApplyConfiguredFirewall(void)
{
    if (CfgInt("fw", 0) == 0) return;
    std::string rf = g_cfgdir.empty() ? std::string() : (g_cfgdir + "/rules.txt");
    ApplyFirewall(rf.empty() ? nullptr : rf.c_str());
}

int RemoveFirewall(void)
{
    ipt_probe();
    ipt({"-D", "OUTPUT", "-j", "REAPER_OUT"});
    int r = ipt({"-F", "REAPER_OUT"});
    ipt({"-X", "REAPER_OUT"});
    logf("fw: removed");
    return r;
}

int PatchAob(pid_t pid, const char *module, const char *aob, int64_t off,
             const void *bytes, size_t n, const char *desc)
{
    return PatchAobN(pid, module, aob, off, bytes, n, desc, 0);
}

int PatchAobN(pid_t pid, const char *module, const char *aob, int64_t off,
              const void *bytes, size_t n, const char *desc, int skip)
{
    if (pid <= 0 || !module || !aob || !bytes || n == 0 || n > 512 || skip < 0) return -1;
    Pat pat;
    if (!pat_parse(aob, pat)) {
        logf("patch: bad pattern '%s'", aob);
        return -1;
    }

    std::vector<Map> maps;
    if (load_maps(pid, maps) != 0) return -1;

    Mem m; mem_open(m, pid);
    std::vector<uint64_t> hits;
    collect_hits(m, maps, module, pat, hits, 64);
    if (hits.size() <= (size_t)skip) {
        mem_close(m);
        logf("patch: %s aob hits=%zu skip=%d in %s", desc ? desc : "?",
             hits.size(), skip, module);
        return -1;
    }

    uint64_t addr = (uint64_t)((int64_t)hits[(size_t)skip] + off);
    uint8_t old[512];
    memset(old, 0, sizeof(old));
    ssize_t r = mem_read(m, addr, old, n);
    if (r != (ssize_t)n) {
        mem_close(m);
        logf("patch: read 0x%llx failed", (unsigned long long)addr);
        return -1;
    }

    ssize_t w = mem_write(m, addr, bytes, n);
    uint8_t chk[512];
    memset(chk, 0, sizeof(chk));
    ssize_t rr = (w == (ssize_t)n) ? mem_read(m, addr, chk, n) : -1;
    mem_close(m);

    if (w != (ssize_t)n || rr != (ssize_t)n || memcmp(chk, bytes, n) != 0) {
        logf("patch: write 0x%llx failed (w=%zd verify=%zd)",
             (unsigned long long)addr, w, rr);
        return -1;
    }

    logf("patch: %s @ 0x%llx (%zu bytes) ok", desc ? desc : "?", (unsigned long long)addr, n);
    return 0;
}

void OnTarget(pid_t pid, const char *module)
{
    if (pid <= 0) return;
    if (module && *module) {
        if (WaitForModule(pid, module, 20000) != 0) {
            logf("target: %s not mapped in pid %d", module, (int)pid);
            return;
        }
    }

    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/oom_score_adj", (int)pid);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        char v[16];
        snprintf(v, sizeof(v), "%d", CfgInt("oom", -900));
        write(fd, v, strlen(v));
        close(fd);
    }

    if (g_cfgdir.empty()) return;
    std::string pf = g_cfgdir + "/patches.txt";
    char *text = read_text(pf.c_str());
    if (!text) return;

    bool freeze = CfgInt("freeze", 1) != 0;
    if (freeze) Freeze(pid, true);

    char *save = nullptr;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
        trim(line);
        if (!*line || *line == '#') continue;

        /* module|aob|offset|bytes|desc|skip (skip optional) */
        char *parts[6] = {0};
        int np = 0;
        char *p = line;
        while (np < 6) {
            parts[np++] = p;
            char *bar = strchr(p, '|');
            if (!bar) break;
            *bar = 0;
            p = bar + 1;
        }
        if (np < 4) continue;
        const char *mod = parts[0];
        const char *aob = parts[1];
        int64_t off = strtoll(parts[2], nullptr, 0);
        const char *hex = parts[3];
        const char *desc = (np >= 5) ? parts[4] : "patch";
        int skip = (np >= 6) ? (int)strtol(parts[5], nullptr, 0) : 0;

        uint8_t bytes[512];
        size_t nb = 0;
        int hv = -1;
        for (const char *q = hex; *q; q++) {
            if (*q == ' ' || *q == '\t' || *q == ':' || *q == ',') continue;
            int v;
            if (*q >= '0' && *q <= '9') v = *q - '0';
            else if (*q >= 'a' && *q <= 'f') v = *q - 'a' + 10;
            else if (*q >= 'A' && *q <= 'F') v = *q - 'A' + 10;
            else { hv = -2; break; }
            if (hv < 0) hv = v;
            else { if (nb >= sizeof(bytes)) { hv = -2; break; } bytes[nb++] = (uint8_t)((hv << 4) | v); hv = -1; }
        }
        if (hv != -1 || nb == 0) {
            logf("patch: bad bytes for '%s'", desc);
            continue;
        }
        PatchAobN(pid, mod, aob, off, bytes, nb, desc, skip);
    }
    free(text);

    if (freeze) Freeze(pid, false);
}

void SpoofThreadNames(void)
{
    size_t n = sizeof(kSpoofNames) / sizeof(kSpoofNames[0]);
    unsigned h = (unsigned)getpid() * 2654435761u;
    const char *name = kSpoofNames[h % n];

    DIR *d = opendir("/proc/self/task");
    if (!d) return;
    struct dirent *e;
    int ok = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char p[128];
        snprintf(p, sizeof(p), "/proc/self/task/%s/comm", e->d_name);
        int fd = open(p, O_WRONLY | O_CLOEXEC);
        if (fd < 0) continue;
        ssize_t w = write(fd, name, strlen(name) > 15 ? 15 : strlen(name));
        close(fd);
        if (w > 0) ok++;
    }
    closedir(d);
    logf("hide: %d thread(s) -> '%s'", ok, name);
}

int AntiFridaHits(void)
{
    int hits = 0;

    DIR *d = opendir("/proc/self/task");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
            char p[128], comm[64];
            snprintf(p, sizeof(p), "/proc/self/task/%s/comm", e->d_name);
            if (read_small(p, comm, sizeof(comm)) != 0) continue;
            for (int i = 0; kFridaNeedles[i]; i++)
                if (strcasestr(comm, kFridaNeedles[i])) hits++;
        }
        closedir(d);
    }

    char *maps = read_text("/proc/self/maps");
    if (maps) {
        char *save = nullptr;
        for (char *line = strtok_r(maps, "\n", &save); line; line = strtok_r(nullptr, "\n", &save)) {
            for (int i = 0; kFridaNeedles[i]; i++)
                if (strcasestr(line, kFridaNeedles[i])) hits++;
        }
        free(maps);
    }
    return hits;
}

void AntiFridaWatchdogStart(void)
{
    /* HardenProcess() forks; threads do not survive fork. Track the pid that
     * owns the watchdog so the child starts its own copy instead of trusting
     * the inherited flag. */
    static bool started = false;
    static pid_t owner = 0;
    pid_t self = getpid();
    if (started && owner == self) return;
    started = true;
    owner = self;
    pthread_t th;
    if (pthread_create(&th, nullptr, frida_watchdog, nullptr) == 0)
        pthread_detach(th);
}

int ReexecFromMemfd(int argc, char **argv)
{
    int in = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
    if (in < 0) {
        logf("memfd: open self: %s", strerror(errno));
        return -1;
    }
    int fd = (int)syscall(__NR_memfd_create, "jit-cache", 0);
    if (fd < 0) {
        logf("memfd: create: %s", strerror(errno));
        close(in);
        return -1;
    }
    uint8_t buf[65536];
    for (;;) {
        ssize_t r = read(in, buf, sizeof(buf));
        if (r < 0) {
            if (errno == EINTR) continue;
            close(in); close(fd);
            return -1;
        }
        if (r == 0) break;
        size_t done = 0;
        while (done < (size_t)r) {
            ssize_t w = write(fd, buf + done, (size_t)r - done);
            if (w < 0) {
                if (errno == EINTR) continue;
                close(in); close(fd);
                return -1;
            }
            done += (size_t)w;
        }
    }
    close(in);
    lseek(fd, 0, SEEK_SET);

    char path[64];
    snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);

    std::vector<char *> av;
    av.push_back(argv[0]);
    for (int i = 1; i < argc; i++) av.push_back(argv[i]);
    av.push_back(nullptr);

    logf("memfd: re-exec %s", path);
    execve(path, av.data(), environ);

    logf("memfd: execve failed: %s", strerror(errno));
    close(fd);
    return -1;
}

} // namespace rxp
