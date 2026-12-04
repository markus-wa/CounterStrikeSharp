# 03: tier0 shim: no NEEDED entry on libtier0, symbols resolved at load

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (tier0 shim). E01 ticket 2. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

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

**Status:** resolved (PR #56, merged into `hardening/spec-e` as 252f25c7)

**Tier:** 1 base · must

**Size / risk:** M · med. `g_pMemAlloc` must be set before `memoverride`'s `operator new` runs in static init; needs a live boot. Data symbols read by inline header code must compile against the in-tree definitions.

- [x] `readelf -d` shows no `NEEDED` on `libtier0.so` (CI check); 02's guard passes with an empty tier0 list
- [x] Doctest: rows resolve by first or alternative name and fall back, against a fake export table; a missing no-fallback row refuses start with the symbol named
- [x] Offline replay: every no-fallback row resolves by at least one name against each archived SDK `libtier0.so` stub where the symbol exists; the AG2 and `CUtlBuffer` re-manglings resolve by alternative name
- [x] Live boot on the laptop: `g_pMemAlloc` is set before the first static-init `operator new`; native test suite and e2e pass as on the base
- [x] Live: with `Msg` hidden (fake name list), the fallback logs to stdout and the tier0 block reports it
- [x] Windows builds and behaves as today (CI build_windows; Windows link unchanged, not run on a Windows server)

## Comments

- 2026-12-03 (agent): From the E02/E04 reviews. `Plat_ExitProcess` is this ticket's: E04 dropped interfaces.a, but `memory_module.cpp` calls it directly, so it stays in `eng/tier0/imports.txt`. `GetCPUInformation` left with mathlib.a (E04); 02's guard reports 64 imports on `hardening/spec-e`. The guard skips weak undefined references, so the `readelf -d` NEEDED check is what catches a weak tier0 reference.
- 2026-12-03 (agent): Implemented on `spec-e/03-tier0-shim` (from `hardening/spec-e` 88dd5b4f, E04 merged), draft PR markus-wa/CounterStrikeSharp#56. `libtier0.so` is off the Linux link line; every tier0 symbol the core used (64 after E04) is defined in-tree with hidden visibility.
  - One table, `src/core/tier0_shim.h` (X-macro rows: id, fallback or none, names to try). Functions are asm trampolines (`jmp *slot(%rip)`, works for varargs and C++ members); data rows (`g_pMemAlloc`, `LOG_CONSOLE`, `LOG_GENERAL`) are variables copied at load. One early constructor does `dlopen("libtier0.so", RTLD_NOLOAD)` + `dlsym`, sets `g_pMemAlloc` before anything allocates, then fills every slot. Pure resolution/formatting in `tier0_shim.cpp`; Linux side in `tier0_linux.cpp`; own parsers in pure `tier0_own.cpp`.
  - Deviation from this ticket's split (37 own / 10 fallback / 17 none): 15 own-only, 31 by name with fallback, 18 without. The `V_StringTo*` ×15, float/double formatting, `V_atoi`, `V_CompareNameWithWildcards`, `UtlVectorMemory_CalcNewAllocationCount` and `Plat_FloatTime` stay tier0's while it exports them and fall back to own code otherwise: the engine calls them through our ConVars/KV3, and tier0's semantics are not trivial. Behaviour is unchanged today; own code only runs when a name disappears.
  - A missing no-fallback row: its slot stays on a stub returning 0 and `Load()` refuses with one line naming the symbol and the names tried. A missing `g_pMemAlloc` gets a malloc allocator so static init survives until then.
  - Guard: `eng/tier0/link-guard.sh` fails on `NEEDED libtier0.so` and on any import the system libs don't define; `eng/tier0/imports.txt` is deleted (the table is the list).
  - Evidence:

    | Check | Result |
    |---|---|
    | `readelf -d` (sniper build) | no libtier0; guard: `no NEEDED libtier0.so, no tier0 imports` |
    | `.init_array` | `ResolveTier0` first |
    | Native doctest | `tier0_shim_test.cpp` (fake table: first, alternative, fallback, missing → refusal line names symbol + names tried) |
    | Archive replay | 12 SDK tier0 stubs (2023-10 … 2026-10) + 1.41.9.7 + 1.42.0.1: every no-fallback row resolves wherever its function exists; `ThreadAtomicNotifyOne` and both `CUtlBuffer` ctors by alternative name on older stubs; 1.42.0.1 all 49 rows by first name |
    | Fallback parity vs real 1.42.0.1 libtier0 | 0 mismatches (9 parsers × 69 inputs × 5 flag sets; vectors/Color; `V_atoi`; float/double text; wildcards; growth grid) |
    | Managed API.Tests | 336 pass |
    | Live e2e smoke | 256 / 0 / 4; Engine Features 72/72; no tier0 line |
    | Live, `Msg`/`CommandLine`/`Plat_GetGameDirectory` hidden | report lists the 3 fallbacks; `css_dump_leaks` prints via own `Msg` to stdout; smoke 256 / 0 |
    | Live, `CUtlString::Set` + `g_pMemAlloc` hidden | refusal line names both, server stays up |

  - Fallback command line omits tier0's prepended absolute exe path (`GetCmdLine` text differs; parameter lookups by name match).
  - Found on the way (pre-existing, not this ticket): `css_dump_schema` segfaults the server (ticket 12); the local archive test `contract: every committed Slot Binding…` aborts on a missing JSON key (hardening-b ticket 12).
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#56, fix 5b46df32. Merged into `hardening/spec-e` (merge 252f25c7); spec PR #53 spec-e→spec-c.
  - Fixed:
    - `ResolveTier0` at constructor priority 100: at 101 it tied with protobuf's allocating initializers and ran first only by link order.
    - `g_pMemAlloc`'s early lookup shares the row's names (`CSSHARP_TIER0_MEMALLOC_NAMES`); an alternative name could otherwise swap allocators under live allocations.
    - A refusal line too long for Metamod's 255-byte error buffer also goes to the console whole (Jul 2025 would have lost 14 names).
    - Trampolines carry CFI; 64 extern-init warnings gone; the link guard also fails on weak non-system references (crt's excepted).
  - Checked OK: varargs/ABI (bare `jmp`), no IBT in the build, own `ThreadGetCurrentId` = tier0's `pthread_self`, no allocator mixing, slot publication under the loader lock.
  - Accepted: the 15/31/18 split (behaviour unchanged while the names are exported). `RefusalAllocator` kept (a `g_pMemAlloc` rename would otherwise crash the whole server in static init).
  - Skipped: `LOG_CONSOLE` falls back to -1 while `LoggingSystem_Log` still resolves (latent, ticket 13); advisory smells.
  - Term: "tier0 shim", as in ADR-0007 and the code. GLOSSARY's _Avoid_ "shim" applies to the Proxy and the Bootstrap only; GLOSSARY gains a tier0 shim entry.
  - Verified at 5b46df32: sniper build + guard + ctest, archive doctest 226/226, live smoke 266/0/4, live seeded 3-symbol refusal (console has the full line, server up). CI all green incl. build_windows.
