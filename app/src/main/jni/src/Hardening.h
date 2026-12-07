#ifndef RXP_HARDENING_H
#define RXP_HARDENING_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

namespace rxp {

/* Load <cfgdir>/rxp.conf, harden this process, start the anti-frida watchdog. */
void Init(const char *cfgdir);

/* Called once the game pid is known: wait for the module, apply patches. */
void OnTarget(pid_t pid, const char *module);

/* Config lookup: rxp.conf key=value, env override RXP_<KEY>. */
int  CfgInt(const char *key, int def);

/* /proc scan, exact package/process-name match. */
pid_t FindPidByPackage(const char *pkg);

/* Cross-process memory: process_vm -> /proc/<pid>/mem -> ptrace PEEK/POKE. */
int ReadMem(pid_t pid, uint64_t addr, void *buf, size_t n);
int WriteMem(pid_t pid, uint64_t addr, const void *buf, size_t n);

/* AOB patch. Pattern supports ?? wildcards, e.g. "48 8B ?? 89".
 * skip selects the nth match (0 = first) when the pattern is not unique. */
int PatchAob(pid_t pid, const char *module, const char *aob, int64_t off,
             const void *bytes, size_t n, const char *desc);
int PatchAobN(pid_t pid, const char *module, const char *aob, int64_t off,
              const void *bytes, size_t n, const char *desc, int skip);

/* Module wait / process freeze / firewall. */
int  WaitForModule(pid_t pid, const char *module, int timeout_ms);
int  Freeze(pid_t pid, bool on);
int  ApplyFirewall(const char *rules_file);
int  RemoveFirewall(void);
/* Applies the firewall when rxp.conf has fw=1. Safe to call once, after the
 * daemon has forked and settled. */
void ApplyConfiguredFirewall(void);

/* Hiding. */
void SpoofThreadNames(void);
void AntiFridaWatchdogStart(void);
int  AntiFridaHits(void);
/* TracerPid of the game, read from its /proc entry. Non-zero means something
 * is attached to it. -1 when the file cannot be read. */
int  TargetTracerPid(pid_t pid);

/* Diagnostic log. Writes to logcat tag RXP and, once Init() has a config dir,
 * appends to <cfgdir>/daemon.log so the floating panel can show it. */
void Log(const char *fmt, ...);

/* Re-exec this binary from an anonymous memfd (no on-disk path). */
int  ReexecFromMemfd(int argc, char **argv);

} // namespace rxp

#endif
