# Spec E: tier0 resolved at runtime, struct layouts checked at boot

Status: ready-for-agent

Part of the incremental hardening effort (`.scratch/incremental-hardening/`).
- **Governed by:** ADR-0007 (this spec's scope decision), ADR-0001 (upstream-shaped, plugin API additive) and ADR-0002 (fail soft per Engine Feature, Resolution Report, `FailMode`).
- **ADR-0007 amends ADR-0001 and ADR-0005**, which left "`dlsym` for tier0, extracted struct layouts" out of the incremental package, on E01's measurements.
- **Vocabulary:** `GLOSSARY.md` (Binding, Engine Feature, Resolution Report, Kill Switch, Vtable Check, Layout Check).
- **Evidence:** `research/findings.md` (same as E01's answer, `issues/01-investigate-tier0-imports-and-struct-layouts.md`). Backtest: `.scratch/incremental-hardening/research/specsplit/e_split.py` on top of `specsplit/split.py` and the G1 model.
- **Base branch for code:** `hardening/spec-c`. Ticket branches start from it and never carry `.scratch/` (`docs/agents/issue-tracker.md`).
- **Spec C merged in:** `hardening/spec-c` merged forward into `hardening/spec-e` (02d608d9, 2026-12-04: C09 production keys, live feed).
- **Dependencies:** spec A's fail-soft path and Resolution Report (done), spec C's Kill Switch and `FailMode` (done). Independent of spec D, but only D removes the Metamod floor (see Backtest).

## Problem Statement

After specs A–C, a Game update that breaks a Binding disables only its Engine Features, slot shifts heal, and data fixes ship without a release. Two kinds of break still take the whole server down, and they account for all 364 outage hours left in the backtest (8 incidents):

- **tier0 link breaks.** `libcounterstrikesharp.so` has a `NEEDED` entry on `libtier0.so` and imports 65 symbols from it (spec-c 4b76e779, v1.0.381; 47 plain C, 18 C++-mangled). When Valve removes or re-mangles one, the dynamic linker refuses to load the core, so nothing of CounterStrikeSharp runs, fail-soft included. This happened in 4 incidents: Armory Oct 2024 (4 symbols), Jul 2025 (14), AG2 Apr 2026 (`ThreadAtomicNotifyOne(Pj)` became `(PKj)`), Jul 2026 (`g_bUpdateStringTokenDatabase`).
  - Most imports are not ours. They come from SDK `.cpp` files compiled into the core (`convar.cpp`, `keyvalues3.cpp`, `entity2/*`, `memoverride.cpp`), SDK header code instantiated in our files, and two static SDK libraries (`interfaces.a`, `mathlib.a`). Only 9 are our own direct calls.
  - New imports arrive silently through header code. That is how `g_bUpdateStringTokenDatabase` came in, through an inline `CUtlStringToken` constructor in 21 of our functions.
- **Hard-coded struct layouts.** 21 places rely on an engine struct layout outside the schema system: entity identity size and handle offset, the pawn component's pawn pointer, the SubclassID VData pointer, the entity-system listener vector and pooled strings, ConVarData, KeyValues3, CGlobalVars, CheckTransmit info, NetworkStateChanged, hit group, EmitSound_t, EntityIO connections and others. When Valve changes one, the code reads garbage and the server crashes; nothing checks them. Among the backtest's outage incidents this happened 5 times: Feb 2024, Dec 2024, Jul 2025, Oct 2025, Jan 2026.

Loading is not the same as working: Jul 2025 broke both at once (14 tier0 symbols, plus the ConVar and KV3 rewrites).

## Solution

Two independent halves. tier0 first, because a link failure stops the core before any check can run.

**tier0 at runtime.** The core has no `NEEDED` entry on `libtier0.so` and no undefined tier0 symbol. Every tier0 symbol it needs is defined in-tree with hidden visibility:
- 37 are replaced by libc or trivial own code (`V_*` string and number functions, `Plat_FloatTime`, `Plat_ExitProcess`, `UtlVectorMemory_FailedAllocation`, …).
- The rest are trampolines resolved once at load by `dlsym` against the already-loaded `libtier0.so`, each with a list of alternative names (a re-mangling such as AG2's `const` or the `CUtlBuffer` flags enum is one more name, no code), and where possible an own fallback (`CommandLine` → `/proc/self/cmdline`, `Msg`/`Warning`/logging → stdout, `Plat_GetGameDirectory` → module path, `UtlVectorMemory_Alloc` → `g_pMemAlloc->Realloc`).
- `g_pMemAlloc` is the only symbol with no fallback. It is a plain C data symbol, unchanged in name since Source 1.
- The two static SDK libraries go: own `InterfaceReg`/`CreateInterface`, own `AngleVectors`.
- Later tickets replace the remaining by-name trampolines with own code (`CUtlString`, `CBufferString`, `CUtlBuffer`, `CSplitString`) or with engine functions bound through Gamedata (entity listeners and pooled strings, which own the `CAtomicMutex` imports).
- A CI link guard fails the build on any tier0 import not in the shim list, so header code can't bring one back unnoticed.

**Struct layouts checked at boot.** Each hard-coded layout is either read from the schema system at boot instead of compiled in, or checked by a boot self-test. A layout that can't be derived or fails its check fails its Binding in the Resolution Report, and spec A's fail-soft path does the rest: only the Engine Features that depend on it are disabled, the startup report says why, `FailMode: crash` and Required Engine Features apply, and a Kill Switch can still disable it by hand.

Linux first. Windows keeps its static tier0 import until a delay-load ticket follows; it must still build.

## User Stories

### Server operator

1. As a server operator, I want CounterStrikeSharp to keep loading when a Game update removes or renames a tier0 export it used, so that a link break never takes all my plugins down.
2. As a server operator, I want the startup report to say which tier0 symbols were resolved by an alternative name or replaced by a fallback, so that I can tell when the shim is carrying a change.
3. As a server operator, I want one clear log line naming the symbol when a tier0 symbol without a fallback is missing, so that the failure is not an opaque linker error.
4. As a server operator, I want a changed engine struct layout to disable only the Engine Features that depend on it, so that my server stays up instead of crashing on garbage reads.
5. As a server operator on Windows, I want CounterStrikeSharp to build and behave exactly as today, so that Linux-first work never regresses Windows.

### Tournament operator

6. As a tournament operator running `FailMode: crash`, I want a core Engine Feature disabled by a failed layout check to stop the server like any other disabled core feature, so that a match never runs on a misread struct.

### Plugin author

7. As a plugin author, I want an Engine Feature disabled by a layout check to look like any other disabled Engine Feature (`IsAvailable` false, typed exception, reason in the report), so that my graceful-degradation code needs no change.
8. As a plugin author, I want entity handles, `*Services.Pawn` and `GetVData` to keep working when Valve moves those fields, so that my plugin doesn't break on a layout change the schema already describes.

### CounterStrikeSharp maintainer

9. As a maintainer, I want CI to fail when a change adds a tier0 import that is not in the shim list, so that SDK header code can't silently reintroduce a link dependency.
10. As a maintainer, I want a tier0 re-mangling fixed by adding one alternative name, so that the fix is one line, not a link investigation.
11. As a maintainer, I want no static SDK libraries linked into the core, so that their tier0 imports go with them.
12. As a maintainer, I want layout checks reported per Binding in the Resolution Report, so that the CI per build (spec C) shows a layout change on the day the build ships.

## Implementation Decisions

### Link guard

- A script lists the unversioned undefined dynamic symbols of the built core (`nm -D --undefined-only`) and removes those provided by libc, libstdc++, libm, libgcc_s and libdl. Every remaining symbol must be in a checked-in shim list; anything else fails the build with the symbol name.
- It starts as a ratchet with today's 65 imports and only ever shrinks. After the shim lands it also asserts that `readelf -d` shows no `NEEDED` entry on `libtier0.so`.
- Runs in the Linux CI build on every PR into `hardening/**`. Windows (`dumpbin /imports`) joins with the delay-load ticket.

### tier0 shim (Linux)

- `libtier0.so` is removed from the link line (`makefiles/linux.base.cmake`). The SDK include paths stay.
- One table in source, one row per tier0 symbol: the in-tree definition (hidden visibility), the names to try in order, and the fallback (own code, or none).
- **Resolution:** one early constructor opens the already-loaded `libtier0.so` with `RTLD_NOLOAD` and resolves every row. `g_pMemAlloc` must be set before `memoverride.cpp`'s `operator new` runs during static initialization; no static-init allocation may reach a null allocator.
- **Missing, with fallback:** the fallback runs; the startup report gets a tier0 block listing every row resolved by an alternative name or by fallback.
- **Missing, no fallback** (`g_pMemAlloc`; the `CUtlString`/`CBufferString`/`CUtlBuffer`/`CSplitString` members until they become own code; `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne` until they move to engine bindings): the core refuses to start, with one log line naming the symbol and every name tried. That is no worse than today's link failure, and the server keeps running without CounterStrikeSharp (a loader-level failure under ADR-0002).
- Alternative names are compiled in. Carrying them in Gamedata so the feed could add one without a release is a later option, not this spec.
- Data symbols (`g_pMemAlloc`, `LOG_CONSOLE`, `LOG_GENERAL`) become in-tree variables or pointers filled at load; inline header code that reads them must compile against the in-tree definition.

### Static libraries and own types

- `interfaces.a` and `mathlib.a` are dropped (Linux; `mathlib.lib` on Windows too if nothing else needs it). Own `InterfaceReg`/`CreateInterface` and own `AngleVectors` replace what the core used.
- Own minimal definitions of the mangled `CUtlString` (6 members), `CBufferString` (4), `CUtlBuffer` (4) and `CSplitString::Split` replace their trampolines. `CBufferString` crosses the engine boundary in ConVar callbacks, so its layout and its allocator (`g_pMemAlloc`) must match the engine's.

### Entity listeners and pooled strings through engine bindings

- The core stops compiling the SDK's `CEntitySystem` listener and pooled-string code (`entity2/entitysystem.cpp`) and calls the engine's own functions instead, bound as Gamedata signatures with Engine Features declared in the catalog. Their failure disables only those Engine Features.
- This removes the `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne` imports and the hard-coded listener-vector layout (Dec 2024, Jan 2026), because the engine's functions own the lock protocol and the layout.

### Layout checks

- Each hard-coded layout becomes a Binding in the Resolution Report: resolved when its value is derived from the schema or its self-test passes, failed with a new failure reason (`LayoutMismatch`) otherwise. The Engine Features that depend on it declare it in the catalog (native `engine_features.cpp`, managed `ManagedEngineFeatures.cs`), as for any other Binding. New Engine Feature ids only where none exists; names are permanent.
- **Read from the schema** (adapt, and fail only if the schema lacks the class or field):
  - `CEntityIdentity` size (schema class size, today 0x70) and handle offset (+0x10, checked against the first schema field at 0x14), used by `EntitySystem.cs`;
  - `CEntityInstance` `m_pEntity` (+0x10);
  - `CPlayerPawnComponent` pawn pointer (+0x38, after `m_pComponentGraphController`@0x30), confirmed by a pawn↔services round trip;
  - SubclassID VData pointer (+4), confirmed by an RTTI probe of the pointed-to object.
  Native and managed both read the derived value; no managed constant remains.
- **Boot self-tests** (check, and disable on failure):
  - schema system: known class/field pairs resolve with plausible offsets and sizes (also covers the Utl containers it is built on);
  - ConVarData: round trip on known cvars, plus the allocator's size of an engine-allocated ConVarData against ours;
  - CGlobalVars: sanity on the first frame (tick count advances, `curtime` monotonic, max clients and map name plausible);
  - KeyValues3: round trip through an engine entry point.
- The remaining layouts (CheckTransmit info, hit group, EmitSound_t, NetworkStateChanged, EntityIO connections, trace/nav/HUD structs) have no schema entry and no cheap self-test: only a displacement read from code or a function fingerprint. That is deferred (ticket 09); until then a human Kill Switch (spec C) is their only protection.

## Backtest

`e_split.py` on top of `split.py`'s A+B+C result, per incident: does CounterStrikeSharp's own link break, does a struct change, and Metamod's own outage hours, which are the floor while loading through Metamod. Assumption kept from G1: with spec C's Kill Switch, IGameSystem and semantic-change items leave the server up with the feature off. Degraded hours are not modelled.

| On top of A–C | Outage | With D (Proxy Mode) |
|---|---|---|
| none | 364.0 h | 364.0 h |
| tier0 at runtime | 298.3 h | 255.3 h |
| struct checks | 300.2 h | 254.7 h |
| both | **156.7 h** | **0 h** |

- These are the corrected numbers: AG2's link item was added to the G1 model on 2026-12-03 from E01 (before: 329 / 288.3 / 265.2 / 146.7 h).
- In Plugin Mode the 156.7 h left are Metamod's own outage on the same incidents; only spec D removes them.
- "Struct checks" assumes every layout is checked, including the deferred ticket 09. With the must set only (tickets 02–08), Jul 2025 and Oct 2025 stay down (CheckTransmit/NetworkStateChanged, EmitSound_t): both ≈ 252 h, with D ≈ 178 h (by hand from the per-incident row).
- Pessimistic case (the NetworkStateChanged and schema-system checks miss in Jul 2025 and Jan 2026): both ≈ 251 h, with D ≈ 181 h.
- Caveat: SDK stubs lag the game, so the stub-only tier0 replay undercounts (the 2024-10-03 stub still exports what Armory removed).

## Testing Decisions

- Good tests assert behaviour at seams: given these tier0 exports, this resolution and these fallbacks; given this schema or this struct content, this Binding outcome and these Engine Features disabled. They don't assert shim internals.
- **Link guard:** fails on a seeded new import, passes on the base.
- **Native doctest (spec A's target):** the shim table resolves rows by first or alternative name and falls back, against a fake export table; own types and own `AngleVectors` match reference behaviour; layout Bindings derive from a fake schema and fail with `LayoutMismatch` on a wrong one; a failed layout Binding disables exactly its Engine Features.
- **Offline replay:** every no-fallback row resolves by at least one of its names against each of the 12 archived SDK `libtier0.so` stubs where the symbol exists.
- **Managed API.Tests:** an Engine Feature disabled by `LayoutMismatch` reports it as its reason; managed entity, pawn and VData accessors use the derived values.
- **Live (laptop CS2 server, Linux):** boot, native test suite and e2e pass; the live checks each ticket names (`g_pMemAlloc` before static-init `operator new`; pawn and VData; the KV3 entry point). Spec C's CI per build boots every new build once it exists.

## Out of Scope

- Windows tier0 (delay-load, ticket 10, deferred; under spec D ticket 22, the Windows follow-up umbrella) and Windows layout checks beyond what builds and fails soft.
- Displacements and fingerprints for layouts without a schema entry (ticket 09, deferred).
- Carrying tier0 alternative names in Gamedata.
- Replacing compiled `convar.cpp` or `keyvalues3.cpp` with own implementations: they are checked, not removed.
- The compiled `IGameSystem` vtable (workstream G) and the own loader (spec D).
- Degraded-hours targets; schema renames and behaviour changes.
- Opening upstream PRs (ADR-0001: fork PRs for now).

## Further Notes

- Sliced into tickets under `issues/` (01 is the investigation, resolved), each with a `Tier:` line:
  - **Tier 0, standalone:** 02 link guard, 04 drop static SDK libraries, 07 layouts read from the schema.
  - **Tier 1, base:** 03 tier0 shim (needs 02).
  - **Tier 2, add-ons:** 05 own Utl types (needs 03), 06 entity listeners and pooled strings through engine bindings (needs 03), 08 boot self-tests (needs 07).
  - **Later, needs-triage:** 09 displacements and fingerprints for the remaining layouts (heuristic; no archived build pair contains these changes), 10 Windows tier0 delay-load (no Windows build archive).
  - **Found during the work:** 11 native entity reads use the derived layouts (from 07's review, must, resolved); all resolved too: 12 `css_dump_schema` segfaults (pre-existing), 13 `LOG_CONSOLE` fallback channel (latent), 14 managed handlers with entity args skip while entity lookup is disabled (from 11), 15 (classname, "*") output hooks never fire (pre-existing upstream, from 11), 16 spec-level review fixes, 17 e2e cases for the tier0 fallback and refusal (from 16), 18 don't crash on a loaded module the core can't reopen by name (from spec D's 15 spike).
  - **Later, not ticketed (from 14):** `HookEntityOutput` handlers (activator and caller are entities) still log one error per call while `cssharp.entity/lookup` is disabled; same skip as 14 (S · low). Registering the same entity-event handler pre and post makes two FunctionReferences (S · low; listeners had it before).
  - **Must set:** 02–08. Order of work: 02–04 first (tier0), then 05–08.
- Live validation E01 flagged: `g_pMemAlloc` before `memoverride`'s static-init `operator new` (03); pawn component and VData (07); a KV3 engine entry point (08).
- Upstream note E card (from E01, corrected): tier0 at runtime plus struct checks cut the outage left after A–C from 364 h to 157 h (0 h with Proxy Mode). All 65 tier0 imports can be resolved at runtime; only `g_pMemAlloc` has no fallback.
