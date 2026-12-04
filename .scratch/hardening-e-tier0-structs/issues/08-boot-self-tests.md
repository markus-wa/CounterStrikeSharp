# 08: Boot self-tests that disable the Engine Feature

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). E01 ticket 7. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** Self-tests for the layouts the core still compiles in, each a layout Binding (07) whose failure disables its Engine Features through spec A's fail-soft path.

- **Schema system:** known class/field pairs resolve with plausible offsets and sizes; this also covers the Utl containers it is built on (Jan 2026 headers). On failure every schema-field Binding fails with `LayoutMismatch`, so schema access throws the typed exception instead of reading garbage.
- **ConVarData:** round trip on known cvars (read through our compiled layout equals the engine's value), plus the allocator's size of an engine-allocated ConVarData against ours. Disables the ConVar and command Engine Features (May 2025, Jul 2025 rewrite).
- **CGlobalVars:** sanity on the first frame (tick count advances, `curtime` monotonic, max clients and map name plausible). Disables `cssharp.server/global-vars`.
- **KeyValues3:** round trip through an engine entry point (Jul 2025). Disables the keyvalues spawn path. Finding the entry point is part of the ticket; if there is none, ship the other three and say so.
- Checks that need a running game (first frame) report late; the Resolution Report shows them pending until then.

**Blocked by:** 07 (the layout Binding and `LayoutMismatch`)

**Status:** resolved (PR #58, merged into `hardening/spec-e` as 4f5b6187)

**Tier:** 2 add-on · must

**Size / risk:** M · med. KV3 needs an engine entry point.

- [x] Doctest: each self-test fails on a deliberately wrong layout (fake data) and disables exactly its Engine Features
- [x] Live: all four pass on the current build; a deliberately broken check (debug switch or fake layout) disables only its features, and the server stays up
- [x] `FailMode: crash` with a failed core self-test stops the server after the report
- [x] Windows builds; checks that can't run on Windows report "not checked", never fail (CI build_windows; not run on a Windows server)

## Comments

- 2026-12-03 (agent): Implemented on `spec-e/08-boot-self-tests` (base `hardening/spec-e` 1aa7aa4f), draft PR markus-wa/CounterStrikeSharp#58, commit b86c78cf. Includes 07's carry-over: the three inferred layouts become self-tests and `layouts.h`'s `shortcut:` is gone.
  - Seven self-tests, each a Layout Binding (or a group of them). Failure → `LayoutMismatch` → spec A fail-soft disables exactly the dependent Engine Features; `FailMode: crash` stops the server. Each runs in a forked child (`RunIsolated`): crash = failed, 5 s timeout = not run; the server never crashes. Checks are pure over given memory (doctests use fake right/wrong layouts).

    | Self-test (keys) | When | Disables |
    |---|---|---|
    | `SchemaClassInfoData_t` (5 classes, 195 fields) | before resolution | every schema-field Binding (schema access throws) |
    | `ConVarData` (sv_cheats, host_timescale round trip + allocator size ≥ ours) | Load, before any ConVar/command registers | 8 ConVar/command features |
    | `KeyValues3` (JSON round trip via `SaveKV3AsJSON`/`LoadKV3FromJSON`) | Load | new `cssharp.entity/key-values` (`CEntityKeyValues`, `DispatchSpawn(keyValues)`) |
    | `sizeof(CEntityIdentity)`, `CEntityIdentity::m_EHandle` | first spawned entity | `cssharp.entity/lookup` |
    | `CPlayerPawnComponent::m_pPawn` | first pawn with services | `cssharp.player/services-pawn` |
    | `CBaseEntity::m_nSubclassID.m_pVData` | first entity with VData | `cssharp.entity/vdata` |
    | `CGlobalVars` | first simulating frame after the tick advances | `cssharp.server/global-vars` |

  - Late ones are `Pending` in the Resolution Report (count as resolved; native summary `…, 7 pending self-test`). A late result republishes the report → native callback `OnResolutionReportChanged` → managed rebuilds the Engine Feature set, logs each newly disabled feature, applies FailMode.
  - Debug switch `CSSHARP_FAIL_SELF_TEST=<key>` forces a failure after the check ran (live tests).
  - Evidence: native build (sniper) + link guard ok; native doctest 211 pass (`self_tests_test.cpp`: each check pass/fail on right/wrong fake layout, exact disable per self-test, schema cascade, `RunIsolated` pass/crash/throw/timeout, Windows "not checked"); managed API.Tests 345 pass; live `layouts.sh` (1.42.0.1): all 7 pass, forced VData failure disables only `cssharp.entity/vdata` late with the server up, FailMode crash exits 1 after the report; live smoke 266/0/4; never-moved and fail-mode cases pass; CI all green first try.
  - Deviations:
    - New public enum member `EngineFeature.EntityKeyValues` (additive Engine Feature id, as the spec allows).
    - Late self-tests (entity, pawn, VData, CGlobalVars) run on the first spawned entity or frame, not "at boot"; until then they are Pending (unverified, in use).
    - The "known cvars" are two whose type/default never changed (`shortcut:`); the allocator check is a lower bound (the engine reports an 8192-byte block).
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#58, merged `hardening/spec-e` 252f25c7 (E03) in as fceb6c1f with no conflicts, fix 03f113d1. Merged into `hardening/spec-e` (merge 4f5b6187); spec PR #53 spec-e→spec-c.
  - Fixed:
    - KV3 entry points were looked up with `dlsym(RTLD_DEFAULT)`, which with 03's shim (no NEEDED libtier0.so) relies on libtier0 being in the global scope; now `dlopen("libtier0.so", RTLD_NOLOAD)` + dlsym, as the shim.
    - `RunIsolated`'s pipe is `O_CLOEXEC` (a concurrent fork+exec elsewhere would keep the write end and turn a finished check into a 5 s timeout); `waitpid` is retried on EINTR.
    - Stale `eng/tier0/imports.txt` reference (deleted by 03).
  - Accepted, `shortcut:` in code: the fork child does non-async-signal-safe work (tier0 allocator, KV3); a lock held at fork hangs the child until the 5 s timeout (NotRun, a game-thread stall, never Failed, server up).
  - Checked OK: timeout/reap/signals/fds in the fork path; late results publish on the game thread and managed swaps the set under lock; Pending counts as usable; Windows reports all 7 "not checked on Windows". Skipped (advisory): `Read<T>` and the RTTI-name read duplicated in `self_tests.cpp` / `core_self_tests.cpp`.
  - Decided by Markus: the Engine Feature name `cssharp.entity/key-values` stays (permanent once released), and `CSSHARP_FAIL_SELF_TEST` stays an env test hook, not config.
  - Verified at 03f113d1: doctest 219/219, API.Tests 346/346, link guard ok, live `layouts.sh` all cases (all 7 self-tests pass incl. KV3 via the tier0 handle; forced VData failure disables only `cssharp.entity/vdata`; late FailMode crash exits 1), smoke 266/0/4, `fail-mode.sh` and `never-moved.sh` ok. CI all green.
