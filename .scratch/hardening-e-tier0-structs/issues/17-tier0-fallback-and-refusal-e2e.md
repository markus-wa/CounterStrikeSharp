# 17: e2e cases for the tier0 shim's fallback and refusal paths

Spec: `.scratch/hardening-e-tier0-structs/spec.md`. Proposed by the spec E review (finding 11, ticket T1). Base branch: `hardening/spec-e`.

**Problem:** 03's tier0 shim gives every row a fallback except `g_pMemAlloc`, where the core refuses to start. Both paths were checked by hand once in 03's review, on a seeded build, and have no committed test: a change to the resolution, the refusal line or the stand-in allocator could break them unnoticed.

**What to build:** A test-only way to hide tier0 exports from the shim's resolver (env `CSSHARP_TIER0_HIDE=<name>[,<name>…]`, read once at load, `shortcut:`-marked and documented as a debug switch like `CSSHARP_FAIL_SELF_TEST`), and an e2e case file `eng/e2e/cases/tier0.sh` for the fallback and the refusal. Not the logging rows' coupling (13).

**Blocked by:** None

**Status:** resolved (PR #81, merged into `hardening/spec-e` as 01ef88da)

**Tier:** found during the work (from the spec E review)

**Size / risk:** S · low-med. A debug env switch in shipped code; needs live runs.

- [x] `CSSHARP_TIER0_HIDE` hides the listed exports from the resolution (functions and data, `g_pMemAlloc`'s early lookup included), documented and `shortcut:`-marked like `CSSHARP_FAIL_SELF_TEST`
- [x] e2e: one function row with a fallback hidden: the server boots, the startup report's tier0 block names the fallback, and the smoke suite passes
- [x] e2e: `g_pMemAlloc` hidden: the core refuses with its documented line (symbol and names tried), .NET never loads, and the server stays up without CounterStrikeSharp
- [x] Each hide-specific assertion fails without the hide (shown once)

## Comments

- 2026-12-04 (agent): Implemented on `spec-e/17-tier0-fallback-e2e` (from `hardening/spec-e` 9cf1a6b0, merged up to f465c4c9), draft PR markus-wa/CounterStrikeSharp#81, commits 12e6ccce and merge 66ba77b4.
  - `CSSHARP_TIER0_HIDE=<name>[,<name>…]` is read once in `ResolveTier0` (`src/core/tier0_linux.cpp`); the lookup skips listed names, so `g_pMemAlloc`'s early lookup and the table both see them as unexported. Documented and `shortcut:`-marked in `core/tier0_shim.h` as `CSSHARP_FAIL_SELF_TEST` is in `core_self_tests.h`. It runs before `g_pMemAlloc` is set, so it allocates nothing: a `string_view` scan, and a lambda capturing two pointers (fits `std::function`'s inline buffer).
  - `eng/e2e/cases/tier0.sh`: fallback (`CommandLine` hidden: report line `tier0 CommandLine: not exported by libtier0.so (tried CommandLine), using own fallback`, `--require-smoke-pass`) and refusal (`g_pMemAlloc` hidden: `[META] Failed to load plugin …: CounterStrikeSharp cannot start: libtier0.so does not export g_pMemAlloc (tried g_pMemAlloc), which have no fallback`, no `.NET`/Bindings line, server stays up). The fallback case uses a non-logging row, so it is independent of 13's logging group (merges clean with 13's head).
  - Evidence:

    | Check | Result |
    |---|---|
    | `tier0.sh` live at 12e6ccce | both ok; smoke 283/279/0/4 |
    | `tier0.sh` live at merged 66ba77b4 | both ok; smoke 284/280/0/4; clean quit (`CNetworkSystem::Shutdown()`) |
    | Same 3 hide-specific assertions, no hide | all 3 fail, exit 5 |
    | Link guard on staged core | no NEEDED libtier0.so, no tier0 imports |
    | clang-format 20.1.8 | clean |
    | CI #81 @ 66ba77b4 | clang-format, gamedata, setup, build_linux, build_windows, build_managed: pass |
  - Checkboxes met: all 4.
- 2026-12-04 (agent): Merged the moved base twice with merge commits: c8a9e802 (E13 #76, as dcc355be; clean) and ce081266 (E18 #82, as 010eab0a; clean). Reran `tier0.sh` live at dcc355be after E13 changed the shim: both cases ok, smoke 284/280/0/4, link guard clean. CI green on dcc355be and on 010eab0a.
