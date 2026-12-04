# 02: CI link guard for tier0 imports

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Link guard). E01 ticket 1. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** A check that fails the build when the core imports a tier0 symbol that is not in a checked-in shim list, so SDK header code can't add a link dependency unnoticed (that is how `g_bUpdateStringTokenDatabase` arrived in Jul 2026).

- A script lists the unversioned undefined dynamic symbols of `libcounterstrikesharp.so` (`nm -D --undefined-only`), drops those provided by libc, libstdc++, libm, libgcc_s and libdl, and compares the rest with the shim list.
- The list starts with today's imports (65 at spec-c 4b76e779; re-measure at the base) and only ever shrinks: the script also fails, with a hint to delete the line, when a listed symbol is no longer imported.
- An unknown import fails with its name and where it likely came from (the `ld -y` hint from E01).
- Runs in the Linux CI build on PRs into `hardening/**`, and locally with one command.

**Blocked by:** None (can start immediately)

**Status:** resolved (PR #49, merged into `hardening/spec-e` as b172c347)

**Tier:** 0 standalone · must

**Size / risk:** S · low.

- [x] The guard passes on the base and fails on a seeded new tier0 call (e.g. one more `V_` function), naming the symbol
- [x] A listed symbol that is no longer imported fails with "remove it from the list"
- [x] Runs in the Linux CI build job and locally
- [x] Windows CI unaffected

## Comments

- 2026-12-03 (agent): Implemented on `hardening/e02-tier0-link-guard` (base `hardening/spec-c` 2133f7b5), draft PR markus-wa/CounterStrikeSharp#48, commit fcdde97d. `eng/tier0/link-guard.sh [BUILD_DIR]` checks the core's undefined dynamic symbols that are strong (`U`) and unversioned, minus everything libc, libstdc++, libm, libgcc_s and libdl define (found via `c++ -print-file-name`), against `eng/tier0/imports.txt`. A new import fails with its mangled and demangled name plus "referenced by" lines (an `nm -A` scan of the core's objects and the SDK's static `.a` files, the `ld -y` equivalent). A listed symbol that is no longer imported fails with "remove it from the list". CI runs it in `build_linux` as the step "No new tier0 imports", right after the build.
- Re-measured at the base: 65 imports (47 C, 18 mangled), the same set as E01 and all of them tier0 exports. Weak undefined references (`__gmon_start__`, `_ITM_deregisterTMCloneTable`, `_ITM_registerTMCloneTable`) are skipped because they can't fail a load; counting them would give 68. Deviation: a weak tier0 reference would also slip past the guard; ticket 03's `readelf -d` NEEDED assertion covers that once the shim lands.
- Verified:

  | Check | Result |
  |---|---|
  | Base, sniper container and host | exit 0, "65 imports, all listed" |
  | Seeded `V_FixSlashes` call in mm_plugin.cpp (not committed) | exit 1, names `V_FixSlashes`, referenced by `src/mm_plugin.cpp.o` |
  | Stale list entry `V_strtrim` | exit 1, "remove it from the list" |
  | Mangled entry or static-lib entry dropped from the list | demangled `CUtlBuffer::CUtlBuffer(int, int, BufferFlags_t)` ← keyvalues3.cpp.o; `Plat_ExitProcess` ← interfaces.a:interfaces.o |
  | Native doctest (container), API.Tests | pass, 335 pass |
  | CI on PR #48 | build_linux (guard: 65 listed), build_windows, build_managed, gamedata, clang-format all pass |

- Not done: Windows `dumpbin` (spec: joins with ticket 10).
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#49 (branch `spec-e/02-tier0-link-guard`, base `hardening/spec-e`, supersedes #48), fixes 5fe5bdef. Merged into `hardening/spec-e`; spec PR #53 spec-e→spec-c.
  - Fixed: a system lib that doesn't resolve now fails with exit 2 instead of reporting false imports; the "referenced by" hint can no longer cut the report short under pipefail; libpthread is added to the system libs; BUILD_DIR defaults to the repo's build/ (local: `eng/tier0/link-guard.sh`); the Linux-only limit is a `shortcut:` pointing to E10.
  - Checked: no tier0 symbol is wrongly dropped as "system" (the overlap is only C++ runtime, and the core has NEEDED on those libs). Portability in sniper (nm 2.35.2, g++ 10.3) OK.
  - CI green at 9bafc2b9, the guard reporting 65 imports, all listed. All four checkboxes met.
  - Open for E03: the spec's `readelf -d` "no NEEDED on libtier0.so" assertion, now a CI-check checkbox there.
