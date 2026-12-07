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
   - resolves the stealth switches from `rxp.conf` (`logcat`, `ptrace`,
     `memfile`, `names`, `oom`) so the defaults below are fixed before any
     game access happens
   - thread names rewritten only when `names=1`
   - `oom_score_adj` written only when `oom` is non-zero
4. `memfd=1` (default): the binary re-execs itself from an anonymous memfd
   (`/memfd:jit-cache (deleted)`), and the on-disk copy is unlinked *before*
   the `execve`, so `/proc/<pid>/exe` and a filesystem sweep both come up
   empty even if the kernel refuses the exec.
5. `HardenProcess()` forks (parent exits), `setsid()`, closes inherited fds,
   overwrites `argv[0]`, `UnlinkSelf()` removes the on-disk binary. Only then
   are the anti-Frida watchdog and, when `fw=1`, the firewall started, so the
   process forks while still single-threaded and installs the rules once.
6. After the menu connects, the daemon waits for `com.dts.freefiremax`,
   resolves `libil2cpp.so`, then calls `rxp::OnTarget(pid, "libil2cpp.so")`:
   module wait, optional `oom_target`, optional freeze, patch file, thaw.
7. A watcher thread re-resolves the pid every 2 s; a game restart re-patches
   the new process instead of using a dead pid.

## Config

`<app files dir>/rxp/rxp.conf`, `key=value`, `#` comments. Environment
override: `RXP_<KEY>` (upper-case), e.g. `RXP_FW=1`. Missing file = all
defaults.

| Key | Default | Meaning |
| --- | --- | --- |
| `memfd` | `1` | re-exec from an anonymous memfd; unlinks the disk copy first |
| `logcat` | `0` | `1` = also print every line to logcat tag `RXP` |
| `ptrace` | `0` | `1` = allow the `PTRACE` fallback when `process_vm` fails |
| `memfile` | `0` | `1` = allow the `/proc/<pid>/mem` fallback |
| `names` | `0` | `1` = rename daemon threads to generic pool names |
| `oom` | `0` | `oom_score_adj` for the daemon itself (non-zero only) |
| `oom_target` | `0` | `oom_score_adj` written to the **game**; leave `0` |
| `freeze` | `1` | freeze game around patch writes only |
| `fw` | `0` | `1` = install the `REAPER_OUT` egress block at startup |
| `frida_kill` | `0` | `1` = exit when Frida/Xposed signatures are seen |

### Why those defaults

`oom_target` is the one that mattered most. An app can read its own
`/proc/self/oom_score_adj`; the normal value is a small positive number, and
`-900` on a running game is a fingerprint that needs no heuristic to spot. The
daemon itself does not need to be hard to kill, so `oom` defaults to `0` (the
write is skipped entirely, not even a `0` is written).

`ptrace` and `memfile` are the only fallbacks that are visible from the game
side: attaching sets the game's `TracerPid`, and `/proc/<pid>/mem` keeps a
descriptor into its address space. Both are off unless a device really needs
them; the normal path never touches either.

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

Order per access: `process_vm_readv/writev` first. `/proc/<pid>/mem` and
`ptrace` `PEEKDATA/POKEDATA` are only reachable when `memfile=1` / `ptrace=1`
respectively, and both are off by default; when neither is enabled a failed
`process_vm` returns an error instead of falling through.

`process_vm_*` is the only path that leaves nothing in the target: no
descriptor into its address space, no `TracerPid`, no entry in its `/proc`
files. Everything below it is detectable in one file read, which is why it is
opt-in.

The fallbacks are not decorative: `process_vm_writev` cannot write a read-only
private mapping (the game's `r-x` code pages), while `/proc/<pid>/mem` with
`FOLL_FORCE` as root can. The host selftest exercises exactly that case and
enables both switches through `RXP_MEMFILE=1` / `RXP_PTRACE=1` before the r-x
patch. A build that only reads the game never needs them.

Writes are still verified by reading the bytes back. `patches.txt` ships as
comments only, so a fresh install writes nothing at all.

### TracerPid canary

The anti-Frida watchdog also reads `TracerPid` from the game's
`/proc/<pid>/status` every 3 s and logs it on change (`audit: game
tracerpid=0`). This is the exact value an anti-cheat can read about itself, so
a non-zero line in `daemon.log` means something is attached to the game and the
memory path is exposed.

## Hiding / anti-analysis

What is deliberately *not* done any more:

- No daemon logcat tag: `logcat=0` by default. A steady `RXP` line in the log
  buffer is a fingerprint, so the file log in app-private storage is the only
  sink. `RxLog.LOGCAT` on the app side is `false` for the same reason.
- No `oom_score_adj` on the game (see `oom_target`), and none on the daemon by
  default.
- No vendor-daemon thread names. The old set borrowed real names (`qseecomd`,
  `time_daemon`, `kworker/u8:1`); a userspace process claiming a kernel-thread
  name, or a vendor daemon name under the wrong SELinux context, is a stronger
  signal than an odd name. `names=1` now uses generic `pool-1-thread-N` /
  `Binder:1_1` names, and it is off by default.
- No `/proc/<pid>/mem`, no `ptrace`, no descriptor into the game.

What is kept:

- `PR_SET_DUMPABLE=0`, `PR_SET_NO_NEW_PRIVS=1`, `setsid`, inherited fds closed,
  `argv[0]` overwritten.
- memfd re-exec with the disk copy unlinked before the exec (no stable on-disk
  artefact).
- Anti-Frida scan of `/proc/self/task/*/comm` and `/proc/self/maps` for
  `frida`, `gum-js`, `gadget`, `linjector`, `gptrace`, `xposed`, `lspatch`,
  `zygisk`, `riru`, `magisk`, `supersu`, `lldb`, `radare`, plus a 3 s watchdog.
- `daemon.log` is created `0600` inside the app's private directory, hard-capped
  at 1 MB.

### Overlay visibility watchdog

`Floater.startOverlayWatchdog()` checks `drawView.isShown()` /
`getGlobalVisibleRect()` once a second and logs the transition
(`overlay: draw view hidden by the foreground app`). If the game ever asks the
system to suppress overlays above its window, the ESP layer vanishes and looks
exactly like a broken offset; the log line separates the two cases.

Known gap: an overlay above the game still causes `FLAG_WINDOW_IS_OBSCURED` on
the game's `MotionEvent`s. `LayoutParams.setTrustedOverlay()` (API 31) would
clear it, but it requires `INTERNAL_SYSTEM_WINDOW` and throws for an ordinary
app, so it is not used. Rendering the ESP anywhere else (for example a
`MediaProjection` surface, which needs a consent dialog) is the only real
alternative.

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

## Diagnostics: floating log panel

The menu header now has a **LOG** button (next to the gear). It opens a
scrollable panel with `COPY`, `CLR` (clear) and refresh, all inside the
floating window, so nothing has to be pulled over `adb` to see why a toggle
does nothing. The bottom bar also has a one-tap **COPY LOG** button that copies
the complete dump (client + daemon + recent `RXP` logcat) straight to the
clipboard without opening the panel; it shows `COPYING…` while the root-side
read runs and a toast with the character count when it lands.

Two files feed it, both in the app's private `files/rxp/` directory:

| File | Written by | Contents |
|---|---|---|
| `client.log` | `RxLog.java` (app process) | constructor steps, root result, daemon copy/launch, menu open, every switch/seekbar action |
| `daemon.log` | `Hardening.cpp` (`rxp::Log`) | daemon start, handshake, target pid, `libil2cpp` base and probe values, ESP stage transitions, every non-ESP request mode, exit reason |

The panel also appends `logcat -d -s RXP` through `su` when it can, which
covers the case where `daemon.log` has an SELinux label the app cannot read.
That section is normally empty now: `logcat=0` keeps the tag off, so the file
is the primary source. Set `logcat=1` in `rxp.conf` when you want both.

How to read it:

- `client.log` stops before `root ok` -> root was denied.
- `copy ... -> false` -> the packaged `assets/sysmon` was stale or unreadable
  (rebuild with `./build-native-assets.sh debug`).
- `daemon launch requested` but no `daemon.log` and no `main: start` -> the
  `su` exec failed or SELinux blocked exec of the data-dir binary.
- `exit 4: target not found` -> the game package never appeared; check
  `com.dts.freefiremax` is installed and was started.
- `exit 5: libil2cpp base not found` -> the game is up but the library is not
  mapped yet; restart the daemon after the match loads.
- `esp: stage=0..2 players=0` -> the pointer chain broke; offsets are stale
  for this game build.
- `req: mode=N` lines show which toggles reached the daemon, so a UI toggle
  that never appears there is a client-side problem, not an offset problem.

Files are capped at 256 KB each and trimmed on `RxLog.init`. Clearing from the
panel truncates both logs; the daemon re-creates `daemon.log` on its next line.

