# 10: `-css_fail_closed` launch parameter

Spec: `.scratch/hardening-d-own-loader/spec.md` (Proxy, Failure).

**What to build:** When the server is launched with `-css_fail_closed` and the core is missing, fails to load, has the wrong ABI version or fails to start, the Proxy aborts server start with the reason instead of failing open. The Proxy reads the parameter from the command line and parses no config files. Plugin Mode ignores it.

**Blocked by:** 05

**Status:** resolved (PR #63, merged into `hardening/spec-d` as 8c673d6e; the install docs came with ticket 12, PR #64, 2aa9b2f1)

**Tier:** 2 add-on · must

**Size / risk:** S · low

- [x] Live: wrong-ABI core without the flag → server runs vanilla; with the flag → server exits with the reason
- [x] Healthy core with the flag → normal boot
- [x] Documented in the install docs (12) (PR #64, merged as 2aa9b2f1)

## Comments

- 2026-12-03 (agent): Implemented on `spec-d/10-fail-closed-switch` (base `hardening/spec-d` c147af7f), draft PR markus-wa/CounterStrikeSharp#63.
  - Every Proxy fail-open path (core missing, dlopen failure, no `CounterStrikeSharpCore` export, wrong ABI, no engine factory, `StartOnOwnHost` failure, an unwritable vtable slot) goes through `Fail(reason)`. Without the parameter: the unchanged fail-open line. With `-css_fail_closed`: `[CounterStrikeSharp] Proxy Mode: CounterStrikeSharp is not loaded and -css_fail_closed is set, stopping the server: <reason>` (stderr plus tier0 `Msg`), then `fflush(nullptr); _exit(1)` before the real `ISource2Server::Init`, so no map loads.
  - Parsing: `/proc/self/cmdline`, read only on failure, through `ArgumentMatcher` (`src/proxy/argument_matcher.h`, streaming). Whole arguments, case-insensitive, like the engine's `FindParm`; a bare switch (`-css_fail_closed 0` is on). No config files; Proxy imports still libc/libdl only. Plugin Mode ignores it; Windows unchanged (the Proxy is Linux-only until 13).
  - Out of scope: Proxy `LoadServer` failures (real server unreachable). Without Metamod the engine aborts by itself (`FATAL ERROR: CAppSystemDict:Unable to create interface Source2ServerConfig001`, probed live); under Metamod it falls back to Plugin Mode, which ignores the parameter.
  - Not covered by e2e: core start failure and the unwritable-slot path with the parameter (same `Fail`, no cheap fixture).
- 2026-12-03 (review agent): Review + fix round on #63, head ab8cb1ae (fix 55f9386b + merge of `hardening/spec-d` 6aec0d0c, gamedata sync). Merged into `hardening/spec-d` as 8c673d6e.
  - Fixed: an unreadable `/proc/self/cmdline` logs `Proxy Mode: could not read /proc/self/cmdline (<strerror>), -css_fail_closed is not checked` before failing open (failing closed there would stop servers that never set the parameter). `proxy-mode.sh` runs the plain no-Metamod boot without the parameter again (the default install was uncovered); the healthy boot with the parameter is a lighter extra case.
  - Checked, no change: the line goes to stderr and tier0 `Msg` (`dlopen("libtier0.so", RTLD_NOLOAD)`), so it appears twice in the captured console (spec-mandated); with `-condebug` it reaches `console.log` once before `_exit(1)`.
  - Skipped: if only the Shutdown slot (4) fails to patch while Init (3) patches, the line says "not loaded" yet the core starts (adjacent slots on one page, practically impossible).
  - Verified: sniper build, doctest 212/0 (ArgumentMatcher 5 cases / 15 assertions), Proxy NEEDED libc + libdl only, `proxy-mode.sh` 9/9 (core missing and ABI 999: fail open without the parameter, exit 1 with it, no map load), Plugin Mode smoke 257/0/4, CI green.
  - For D12's docs: the parameter is a bare switch, and it protects only while the Proxy loads. Once a game update drops the gameinfo line, the server runs vanilla (no Metamod) or in Plugin Mode (Metamod) and the parameter is never read.
  - Open, being investigated in D12's review: with the Proxy line above `Game csgo`, the engine's default write path moves to `csgo/addons/counterstrikesharp/proxy/` (`-condebug` wrote `console.log` there, not to `csgo/`). Other files the server writes may move too. (Since then: documented as a known issue in 12, fixed by 19, PR #73, 333b7da3.)
