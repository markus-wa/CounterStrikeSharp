# 03: tier0 shim: no NEEDED entry on libtier0, symbols resolved at load

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (tier0 shim). E01 ticket 2. Base branch: `hardening/spec-c`.

**What to build:** The core links without `libtier0.so` and defines every tier0 symbol it uses in-tree, so a removed or re-mangled export no longer stops it loading.

- Remove `libtier0.so` from `makefiles/linux.base.cmake`'s link line; the SDK include paths stay.
- One table in source, one row per tier0 symbol: in-tree definition (hidden visibility), names to try in order, fallback (own code, or none). From E01's per-symbol answer:
  - 37 replaced by libc or trivial own code (`V_*` incl. the 15 `V_StringTo*`, `Plat_FloatTime`, `Plat_IsInDebugSession`, `Plat_ExitProcess`, `Plat_FatalError`, `Plat_NonFatalErrorFunc`, `UtlRBTree_FailedInsertDuplicate`, `UtlVectorMemory_FailedAllocation`, `UtlVectorMemory_CalcNewAllocationCount`, `ThreadGetCurrentId`, `GetCPUInformation`);
  - 10 by name with a fallback (`CommandLine` → `/proc/self/cmdline`; `Plat_GetGameDirectory` → module path; `Msg`, `Warning`, `ConMsg`, `LoggingSystem_Log`, `LoggingSystem_IsChannelEnabled`, `LOG_CONSOLE`, `LOG_GENERAL` → stdout; `UtlVectorMemory_Alloc` → `g_pMemAlloc->Realloc`);
  - by name with no fallback: `g_pMemAlloc`; the 15 `CUtlString`/`CBufferString`/`CUtlBuffer`/`CSplitString` members (until 05); `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne` (until 06). Alternative names cover the known re-manglings: `ThreadAtomicNotifyOne(Pj)`/`(PKj)` and the `CUtlBuffer` flags enum.
- One early constructor opens the loaded `libtier0.so` with `RTLD_NOLOAD` and resolves every row. `g_pMemAlloc` is set before `memoverride.cpp`'s `operator new` runs in static init; no static-init allocation reaches a null allocator.
- A missing no-fallback row makes the core refuse to start, with one log line naming the symbol and the names tried. The server keeps running without CounterStrikeSharp.
- The startup report gets a tier0 block listing rows resolved by an alternative name or by fallback.
- 02's guard switches to "no `NEEDED` libtier0, and every remaining import is a libc/libstdc++/libm/libgcc_s/libdl symbol"; its list becomes the shim table.

**Blocked by:** 02 (the guard proves the shim complete)

**Status:** ready-for-agent

**Tier:** 1 base · must

**Size / risk:** M · med. `g_pMemAlloc` must be set before `memoverride`'s `operator new` runs in static init; needs a live boot. Data symbols read by inline header code must compile against the in-tree definitions.

- [ ] `readelf -d` shows no `NEEDED` on `libtier0.so` (CI check); 02's guard passes with an empty tier0 list
- [ ] Doctest: rows resolve by first or alternative name and fall back, against a fake export table; a missing no-fallback row refuses start with the symbol named
- [ ] Offline replay: every no-fallback row resolves by at least one name against each archived SDK `libtier0.so` stub where the symbol exists; the AG2 and `CUtlBuffer` re-manglings resolve by alternative name
- [ ] Live boot on the laptop: `g_pMemAlloc` is set before the first static-init `operator new`; native test suite and e2e pass as on the base
- [ ] Live: with `Msg` hidden (fake name list), the fallback logs to stdout and the tier0 block reports it
- [ ] Windows builds and behaves as today

## Comments

- 2026-12-03 (agent): From the E02/E04 reviews. `Plat_ExitProcess` is this ticket's: E04 dropped interfaces.a, but `memory_module.cpp` calls it directly, so it stays in `eng/tier0/imports.txt`. `GetCPUInformation` left with mathlib.a (E04); 02's guard reports 64 imports on `hardening/spec-e`. The guard skips weak undefined references, so the `readelf -d` NEEDED check is what catches a weak tier0 reference.
