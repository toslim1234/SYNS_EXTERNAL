# RXP hardening layer for `sysmon`

Runtime hardening recovered from `REAPERX-GODMODE`'s daemon, wired into this
project's existing `sysmon` executable. Everything is opt-in through a config
directory; no offset, AOB or game address is invented or shipped.

## Files

| File | State |
| --- | --- |
| `app/src/main/jni/src/Hardening.h` | new |
| `app/src/main/jni/src/Hardening.cpp` | new, all mechanisms |
| `app/src/main/jni/src/HardeningRules.inc` | generated, 96 decrypted `REAPER_OUT` rules |
| `app/src/main/jni/src/Server.cpp` | include, `main()` init/memfd/`OnTarget`, restart watcher |
| `app/src/main/jni/Android.mk` | `src/Hardening.cpp` added to the `sysmon` module |
| `app/src/main/java/com/bluesync/service/Initialize.java` | writes config, passes its path to the daemon |

Originals are preserved in `.rxp_backup/`.

## Runtime flow

1. `Initialize` copies `sysmon` from assets and creates
   `<app files dir>/rxp/` with `rxp.conf` and `patches.txt` (both created only
   if missing, so user edits survive).
2. One `su -c` shell does `chmod 700 <daemon>; exec <daemon> <cfgdir>`.
3. `main()` calls `rxp::Init(cfgdir)`:
   - `PR_SET_DUMPABLE=0`, `PR_SET_NO_NEW_PRIVS=1`
   - thread names rewritten to vendor daemon names
   - `oom_score_adj` from config
4. Optional `memfd=1`: the binary re-execs itself from an anonymous memfd
   (`/memfd:jit-cache (deleted)`), so `/proc/<pid>/exe` no longer points at a
   file in the app directory.
5. `HardenProcess()` forks (parent exits), `setsid()`, closes inherited fds,
   overwrites `argv[0]`, `UnlinkSelf()` removes the on-disk binary. Only then
   are the anti-Frida watchdog and, when `fw=1`, the firewall started, so the
   process forks while still single-threaded and installs the rules once.
6. After the menu connects, the daemon waits for `com.dts.freefiremax`,
   resolves `libil2cpp.so`, then calls `rxp::OnTarget(pid, "libil2cpp.so")`:
   module wait, `oom_score_adj` for the game, optional freeze, patch file,
   thaw.
7. A watcher thread re-resolves the pid every 2 s; a game restart re-patches
   the new process instead of using a dead pid.

## Config

`<app files dir>/rxp/rxp.conf`, `key=value`, `#` comments. Environment
override: `RXP_<KEY>` (upper-case), e.g. `RXP_FW=1`. Missing file = all
defaults.

| Key | Default | Meaning |
| --- | --- | --- |
| `oom` | `-900` | `oom_score_adj` for daemon and game |
| `memfd` | `0` | `1` = re-exec from anonymous memfd |
| `freeze` | `1` | freeze game around patch writes only |
| `fw` | `0` | `1` = install the `REAPER_OUT` egress block at startup |
| `frida_kill` | `0` | `1` = exit when Frida/Xposed signatures are seen |

`RXP_IPTABLES` can point at a specific `iptables` binary. Otherwise the daemon
tries `/system/bin`, `/system/xbin`, `/vendor/bin`, `/usr/bin`, `/usr/sbin`,
then `PATH`.

## Patch file

`<app files dir>/rxp/patches.txt`, one patch per line:

```
module|aob|offset|bytes|desc|skip
```

| Field | Meaning |
| --- | --- |
| `module` | substring matched against `/proc/<pid>/maps` paths, e.g. `libil2cpp.so` |
| `aob` | byte pattern; `??` = wildcard, separators are space/tab/`,`/`:` |
| `offset` | signed byte offset added to the chosen hit |
| `bytes` | bytes to write, read back and compared after the write |
| `desc` | log label |
| `skip` | optional, 0-based index of the hit to use (at most 64 hits are collected) |

Pattern rules: every two nibbles form one byte. `??` is a fully wildcard byte,
`A?` fixes only the high nibble, `?A` only the low nibble, and a lone hex digit
means high-nibble-only. Spaces are byte separators, so `9 0` is two bytes while
`90` is one.

No patch lines are shipped. The default file is comments only, so a fresh
install modifies no game memory.

Resolving real values (on the rooted device, per game build):

1. Pull the target module, e.g.
   `/data/app/~~.../com.dts.freefiremax-.../lib/arm64/libil2cpp.so`.
2. Analyze it in Ghidra/IDA and pick a byte signature that is unique in the
   module (or note its hit index for `skip`).
3. Confirm the hit and the bytes to write; put the line in `patches.txt`.
4. Watch `logcat -s RXP` for `patch: <desc> @ 0x... ok` or a rejection.

Wrong AOBs fail cleanly: nothing is written unless the pattern matched, the
read-back equals the intended bytes, and a missing/oversized `skip` returns an
error.

## Firewall

`fw=1` builds or flushes the `REAPER_OUT` chain, applies the 96 built-in rules
(decrypted from the original daemon) and inserts `OUTPUT -> REAPER_OUT` once.
`<cfgdir>/rules.txt`, when present, replaces the built-in list: one iptables
argument line per entry, a leading `-w` is accepted and normalized.

The daemon probes `iptables -w` first and continues without it if the vendor
binary is older. Removing the block manually:

```sh
iptables -D OUTPUT -j REAPER_OUT
iptables -F REAPER_OUT
iptables -X REAPER_OUT
```

These rules block Garena/MSDK endpoints, so the game will most likely drop its
connection. That is the original behaviour; keep `fw=0` for normal play.

## Memory engine

Order per access: `process_vm_readv/writev` -> `/proc/<pid>/mem` -> `ptrace`
`PEEKDATA/POKEDATA`, with full read-back verification for writes.

The fallback chain is not decorative: `process_vm_writev` cannot write a
read-only private mapping (the game's `r-x` code pages), while
`/proc/<pid>/mem` with `FOLL_FORCE` as root can. The host selftest exercises
exactly that case: the patch lands in an `r-x` private file mapping after the
`process_vm` write is refused.

## Hiding / anti-analysis

- Thread `comm` renamed to one of 30 vendor daemon names taken from the
  original (`qmi-proxy`, `cnss-daemon`, `thermal-engine`, ... `kworker/u8:1`).
- `PR_SET_DUMPABLE=0`, `PR_SET_NO_NEW_PRIVS=1`, `setsid`, inherited fds closed,
  `argv[0]` overwritten.
- Optional memfd re-exec and self-unlink (no stable on-disk artefact).
- Anti-Frida scan of `/proc/self/task/*/comm` and `/proc/self/maps` for
  `frida`, `gum-js`, `gadget`, `linjector`, `gptrace`, `xposed`, `lspatch`,
  `zygisk`, `riru`, `magisk`, `supersu`, `lldb`, `radare`, plus a 3 s watchdog.
- No world-readable log file: everything goes to logcat tag `RXP`.

## Build

Android Studio / Gradle with NDK `24.0.8215888`, `arm64-v8a`, minSdk 21.
Nothing in this layer needs an extra dependency; the daemon still links
`-llog -lz`.

The APK was not built in this environment: no Android SDK/NDK is installed
here, so only the native source was compiled and tested on the host.

## What is verified, and what is not

Verified on this machine (x86_64 host build of `Hardening.cpp`, 15 checks):

- `ReadMem` / `WriteMem` with verification
- AOB patch into an `r-x` private file mapping, read-back `cccc`
- absent pattern rejected; `skip` past the hit count rejected
- duplicate pattern with `skip=1` patched only the second site
- freeze/thaw via SIGSTOP (sandbox `/proc` reports stale `S`, `waitpid`
  reported stop and continue correctly)
- thread-name spoof
- clean-process anti-Frida result
- firewall pipeline including `-w` fallback and `OUTPUT` jump insertion

Not verified here, needs the rooted device:

- arm64 `process_vm_*` syscall numbers and Android `/proc/<pid>/mem`
  permissions on the real game
- cgroup v1/v2 freeze on the device kernel
- real `iptables` behaviour and SELinux policy for `su` domain
- APK/Gradle build, JNI/overlay interaction
- any game-specific patch, because none is shipped
- anti-cheat reaction

## Reproduce the host checks

```sh
cd tools/host_selftest
make test
```

15 checks: read/write, r-x AOB patch with read-back, absent pattern, `skip`
selection and out-of-range, freeze/continue events, thread rename, clean
anti-Frida result, firewall create/flush/rules/`-w` fallback/`OUTPUT` jump.
It needs only a C++17 compiler and Linux; no NDK.

## Limits

- External memory access only; this project does not inject a `.so`.
- Root (`su`) is mandatory.
- Patches are per game build; a Free Fire update invalidates AOBs.
- Target is `com.dts.freefiremax` only. The package name is XOR-decoded at
  runtime, not stored as plaintext.
- The firewall can make login fail by design; it is off by default.
