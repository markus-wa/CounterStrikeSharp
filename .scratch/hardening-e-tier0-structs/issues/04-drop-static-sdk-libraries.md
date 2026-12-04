# 04: Drop interfaces.a and mathlib.a

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Static libraries and own types). E01 ticket 3. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** The core no longer links the static SDK libraries, so their tier0 imports go with them.

- `interfaces.a` is pulled in only by `InterfaceReg` in `mm_plugin.cpp` (and brings `Plat_ExitProcess`): replace it with own `InterfaceReg`/`CreateInterface`.
- `mathlib.a` is pulled in only by `AngleVectors` in `natives_raytrace` (and brings `GetCPUInformation`): replace it with an own `AngleVectors`.
- Remove both from `makefiles/linux.base.cmake`; on Windows remove `mathlib.lib` too if nothing else needs it. `tier0.lib` stays (10).
- Shrink 02's list by any symbol no longer imported.

**Blocked by:** None (can start immediately)

**Status:** resolved (PR #51, merged into `hardening/spec-e` as 88dd5b4f)

**Tier:** 0 standalone · must

**Size / risk:** S · low.

- [x] The link line has neither library; the build passes on Linux and Windows
- [x] Doctest: own `AngleVectors` matches reference vectors
- [x] Live: Metamod loads the plugin (`CreateInterface` works), and raytrace natives return the same results as on the base

## Comments

- 2026-12-03 (agent): Implemented on `hardening/e04-drop-sdk-static-libs` (base `hardening/spec-c` 2133f7b5), draft PR markus-wa/CounterStrikeSharp#50, commit dcafb35c. Linux and Windows link lines no longer name `interfaces.a`/`mathlib.a` (`interfaces.lib`/`mathlib.lib`); `tier0` stays.
  - What the link actually used (linker map of the base), now in `src/core/sdk_static_libs.cpp` with the SDK's own declarations:
    - interfaces.a: `InterfaceReg`, exported `CreateInterface` (PLUGIN_EXPOSE / Metamod), and the 4 globals the core and compiled SDK code read: `g_pCVar`, `g_pGameResourceServiceServer`, `g_pNetworkServerService`, `g_pSource2GameEntities`.
    - mathlib.a: `AngleVectors` ×2, and also `VectorAngles` ×2 (natives_vector), `MatrixInitialize`, `vec3_origin`, `quat_identity` (SDK header code).
  - Deviation: the link used 11 symbols, not the 2 (`InterfaceReg`, `AngleVectors`) this ticket named; without the rest mathlib.a can't go. And `Plat_ExitProcess` stays imported: our own `memory_module.cpp` calls it too, so it is ticket 03's.
  - `AngleVectors`/`VectorAngles` are in pure `src/core/angle_math` (tested by tests/native). They repeat mathlib_base's operations in its order (x87 `fsincos`, `atan2f`, `rsqrtss` + Newton step; `sin`/`cos` on Windows like the SDK).
  - Evidence:

    | Check | Result |
    |---|---|
    | `nm -D --undefined-only` (CI container build) | 418 → 402. Removed: `GetCPUInformation` (tier0 65 → 64) and 15 libm/libc names only mathlib.a used. Added: none. |
    | Exports | 644 → 259. All 385 removed were defined by the dropped archive objects (118 `g_p*`, `Four_*`, `SinCosTable`, …); none added; `CreateInterface` still exported. |
    | Bit-exact vs mathlib.a (one-off harness linking mathlib.a) | 2M random inputs per function, 12M comparisons, 0 mismatches |
    | Native doctest (container) | pass; new `angle_math_test.cpp` checks reference vectors printed by mathlib.a |
    | Managed API.Tests | 335 pass |
    | Live e2e, base 2133f7b5 vs branch (Plugin Mode, de_dust2) | smoke 256/0/4 on both. Probe plugin identical, 1697 lines bit-exact: `ANGLE_VECTORS`, `VECTOR_ANGLES` (400 inputs each), 96 `TraceShape` hit points. |
    | CI on PR #50 | all pass (build_linux on rerun: sniper image pull TLS timeout) |

- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#51 (branch `spec-e/04-drop-sdk-static-libs`, base `hardening/spec-e`, supersedes #50). Merged into `hardening/spec-e`; spec PR #53 spec-e→spec-c.
  - Merged spec-e (E02 link guard) in and dropped `GetCPUInformation` from `eng/tier0/imports.txt` (91ba4115); the guard passes with 64 imports.
  - Review fixes (c9193eab): `std::numbers` instead of own pi constants, a comment on why 2-arg `VectorAngles` converts in double and the pseudo-up overload in float, 1-arg `AngleVectors` delegates to the 4-arg one.
  - `shortcut:` in angle_math.h: Windows angle math is not bit-checked against mathlib.lib (`sin`/`cos`, MSVC /fp mode); only Linux was compared bit-exact. Upgrade when a Windows harness can link mathlib.lib.
  - No ODR, export or consumer issues found; `CreateInterface` stays exported on both platforms.
  - Checks: CI all green incl. Windows (run 47101894331); local container build, doctest, managed 335, live e2e smoke 256/0/4.
