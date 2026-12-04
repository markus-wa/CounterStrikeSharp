# 01: Investigate tier0 imports and hard-coded struct layouts

Effort: possible spec E (tier0 resolved at runtime + struct layouts checked at boot). Not specced when filed; this ticket decided to spec it (specced 2026-12-03, `spec.md`). Origin: upstream-note alignment, Q2 (2026-11-25). In the note it is step D, badged "consider", with both parts (tier0, struct layouts) marked "investigate".

Type: research

**Status:** resolved

**Tier:** 0 standalone · must (decides spec E)

**Blocked by:** None

## Why

After A–C, 364 outage hours remain over 8 incidents (329 h over 7 before AG2's link item was added to the G1 model on 2026-12-03 from this ticket). All of them come from tier0 link breaks (`link`, 4 incidents) and hard-coded struct layouts (`struct`, 6 incidents). Hand estimate from `G1/model.py` + `own-loader/findings.md`:

| On top of A–C | Outage left |
|---|---|
| tier0 at runtime only | ~288 h (measured, corrected: 298.3 h) |
| struct checks only | ~265 h (measured, corrected: 300.2 h) |
| both | ~147 h (measured, corrected: 156.7 h; Metamod's own outage is the floor while loaded through Metamod) |
| both + D (Proxy Mode) | near 0 |

This is the biggest lever left, and the only thing that makes D move hours. It was unmodelled and unsized when filed (measured in the Answer below).

## Questions to answer (Linux first)

1. **tier0 import inventory.** List every undefined symbol `libcounterstrikesharp.so` imports from `libtier0.so` (`nm -D`), at the current release and at the releases before each L incident (Feb 2024, Armory Oct 2024, Jul 2025, Apr 2026, Jul 2026). Attribute each one to its origin:
   - our own code;
   - a static SDK library (tier1, interfaces, mathlib, …);
   - inline SDK header code (templates and constructors that reach tier0 globals, e.g. `CUtlStringToken` → `g_bUpdateStringTokenDatabase`).
2. **Per symbol, the cheapest way out:**
   - `dlsym` a C export with a fallback;
   - replace it with a minimal own type (ModSharp's approach);
   - drop the static library;
   - unavoidable.

   Count how many remain unavoidable.
3. **Replay.** Across the 11 SDK `libtier0.so` snapshots (~1,360 exports removed or re-mangled), how many of the documented CounterStrikeSharp load failures would the result of question 2 have avoided?
4. **Struct layout inventory.** Enumerate every struct layout CounterStrikeSharp relies on outside the schema system:
   - `CEntityInstance`;
   - `ConVarData` and ConVar;
   - Utl containers;
   - `CGlobalVarsBase`;
   - KeyValues3;
   - server-side client classes and `INetworkGameServer`;
   - any others the code uses.

   For each one:
   - how often it changed in the ~12 `struct` incidents;
   - which plugin-visible APIs or core features depend on it;
   - whether it can be checked at boot: a size via RTTI or allocator, a field via schema or a known accessor's disassembly, or a fingerprint of a function that reads it.
5. **Re-run the estimate.** Add "tier0 at runtime", "struct checks" and "both" scenarios (with and without D) to the backtest (`specsplit/split.py` or `G1/model.py`), replacing the hand estimate above. Keep the assumption about M/G kill-switch softening explicit.
6. **Windows.** Note what the same imports look like on Windows (`server.dll` imports, Metamod issue alliedmodders/metamod-source#279: a static tier0 import fails `LoadLibrary` for the whole DLL). Linux-only analysis is fine; say what is unknown.

## Deliverable

- A findings file next to this ticket: the inventories, the per-symbol answers, the replay result and the re-run backtest numbers.
- A recommendation: spec E yes or no. If yes, a ticket list with size (S/M/L/XL) and risk (low/med/high, naming what makes it risky).
- One line for the upstream note's E card to replace "estimated, not modelled".

## Pointers

- Backtest: `.scratch/incremental-hardening/research/G1/model.py`, `specsplit/split.py`.
- Metamod overlap per incident: `.scratch/incremental-hardening/research/own-loader/findings.md` §1 (S2 column = own loader + `dlsym` tier0 + slots as data).
- Archived builds: `~/dev/cs2-builds/<build-id>/`; full research archive: `~/dev/other/cssharp-hardening-research/scratchpad/`.
- SDK history: the hl2sdk-cs2 / s2sdk commit history used for "42 forced SDK changes" in the internal report.
- Non-goals here: implementing anything; changing D's scope.

## Answer

**Spec E: yes. tier0 at runtime first, then struct checks.** The two halves are independent; the outage drop comes mostly from doing both.

**1. tier0 import inventory (Linux, `nm -D`).**
- Counted: imports that carry no version, exist in tier0, and are not provided by libstdc++/libc/libm/libgcc_s.
- spec-c (4b76e779) and v1.0.381: the same 65 (47 plain C names, 18 C++-mangled).
- Before each incident: v160 28, v266 45, v1.0.328 66, v1.0.365 60, v1.0.370 60.
- Origin (from an `ld -y` trace plus which function makes each call):
  - **SDK `.cpp` files compiled into the core:** `tier0_perproject/convar.cpp` (42 refs), `keyvalues3.cpp` (21), `entity2/entitysystem|entitykeyvalues|entityidentity.cpp` (22), `memoverride.cpp`.
  - **SDK header code instantiated in our own files:** `CvarTypeTrait_*` in convar_manager/natives_convars/natives_commands, `CUtlVectorMemory_Growable` in customhudlayout, `CUtlString`/`CBufferString`/`CCommand` members, `CUtlRBTree` in schema.cpp, `V_strlen`/`V_stricmp` macros.
  - **Static SDK libraries (2):** `interfaces.a` (pulled in by `InterfaceReg` in mm_plugin.cpp) → `Plat_ExitProcess`; `mathlib.a` (pulled in by `AngleVectors` in natives_raytrace) → `GetCPUInformation`.
  - **Our own direct calls (9):** `CommandLine`, `Msg`, `Warning`, `Plat_FloatTime`, `Plat_GetGameDirectory`, `Plat_ExitProcess`, `V_snprintf`, `V_stricmp_fast`, `V_tier0_strlen`.

**2. Cheapest way out per symbol (65).**
- **37: replace with libc or trivial own code.** `V_*` string and number functions (27, including 15 `V_StringTo*`), `Plat_FloatTime`, `Plat_IsInDebugSession`, `Plat_ExitProcess`, `Plat_FatalError`, `Plat_NonFatalErrorFunc`, `UtlRBTree_FailedInsertDuplicate`, `UtlVectorMemory_FailedAllocation`, `UtlVectorMemory_CalcNewAllocationCount`, `ThreadGetCurrentId`, `GetCPUInformation`.
- **10: `dlsym` with a fallback.** `CommandLine` (fallback: `/proc/self/cmdline`), `Plat_GetGameDirectory` (fallback: module path), `Msg`, `Warning`, `ConMsg`, `LoggingSystem_Log`, `LoggingSystem_IsChannelEnabled`, `LOG_CONSOLE`, `LOG_GENERAL` (fallback: stdout), `UtlVectorMemory_Alloc` (fallback: `g_pMemAlloc->Realloc`).
- **15: own minimal type.** Define the mangled `CUtlString` (6), `CBufferString` (4), `CUtlBuffer` (4) and `CSplitString::Split` members in-tree.
- **3: tied to engine state.**
  - `g_pMemAlloc`: `dlsym`, no fallback. It is a plain C data symbol, unchanged in name since Source 1.
  - `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne`: they lock the engine's pooled-string table. Use `dlsym` with a list of alternative names; otherwise call the engine's own functions through a binding.
- Dropping the static libraries: 2 symbols (own `InterfaceReg`/`CreateInterface`, own `AngleVectors`).
- **Unavoidable as link-time imports: 0. Without any fallback: 1 (`g_pMemAlloc`).**
- Generic shape: no `NEEDED` entry on libtier0; every symbol defined in-tree with hidden visibility as a trampoline, resolved at load; a CI link check blocks any new import. New imports arrive silently through SDK header code, which is how `g_bUpdateStringTokenDatabase` came in.

**3. Replay.**
- 12 SDK stubs, 11 refreshes, 1,357 exports removed.
- 90 distinct tier0 imports across 11 releases plus spec-c; 20 of them were ever removed.
- Load failures documented for CounterStrikeSharp itself, pinned by diffing pre-incident and fix-release imports:

| Incident | Missing symbols | Where they came from |
|---|---|---|
| Armory, Oct 2024 | 4: `_AssertValid*` ×3, `CSplitString::Construct` | `_AssertValid*`: static `tier1.a` strtools; `CSplitString::Construct`: KV3 array readers in keyvalues3.cpp |
| Jul 2025 | 14: `UtlMemory_*` ×3, `CRawAllocator` ×2, `CUtlMemoryBlockAllocator` ×5, `CUtlBuffer` constructors ×2, `Plat_FatalErrorFunc`, `VProfScopeHelper` | entitysystem.cpp, keyvalues3.cpp, `CCommand::Tokenize`, `CUtlMemory` templates; `VProfScopeHelper` from our own `VPROF` macros |
| AG2, Apr 2026 | `ThreadAtomicNotifyOne(Pj)`, now `(PKj)` | `CAtomicMutex` and pooled strings |
| Jul 2026 | `g_bUpdateStringTokenDatabase` | inline `CUtlStringToken` constructor in 21 of our functions |

- The question 2 approach avoids the load failure in **4 of 4**. 3 of the 20 symbols changed name only (the AG2 `const`, the `CUtlBuffer` flags turning into an enum), so a list of alternative names fixes them with no code.
- Feb 2024 broke only Metamod: v160/v161 import none of the 27 removed exports.
- Loading is not the same as working. Jul 2025 also rewrote the KV3 context and ConVar, so those features still need struct checks.
- Caveat: SDK stubs lag the game. The 2024-10-03 stub still exports what Armory removed, so a stub-only replay undercounts.

**4. Struct layouts (21 sites).**

| Layout | Changes in incidents | Depends on it | Boot check |
|---|---|---|---|
| CEntityIdentity size 0x70, handle at +0x10 (EntitySystem.cs) | 1 (Oct 2025, 0x78→0x70) | every entity lookup (core) | read from the schema: class size 112; first schema field at 0x14 |
| CEntityInstance `m_pEntity` +0x10 (CEntityInstance.cs) | 0 | entity handles (core) | read from the schema |
| SubclassID VData pointer +4 (CBaseEntity.cs:99 at the time) | 1 (Feb 2024, +8→+4) | `GetVData` | RTTI probe of the pointer |
| CPlayerPawnComponent pawn +0x38 | 1 (Jan 2026, +0x30→+0x38) | `*Services.Pawn` | schema: sits after `m_pComponentGraphController`@0x30, size 72; plus pawn↔services round trip |
| CEntitySystem listener vector and pooled strings (compiled entity2) | 2 (Dec 2024, Jan 2026) | entity listeners, inputs, targetnames | RTTI-check the vector's elements, or call the engine's own functions through bindings |
| ConVarData / ConVar (compiled convar.cpp + inline) | 2 (May 2025, Jul 2025 rewrite) | ConVar, FakeConVar, commands, CCommand | round trip on known cvars, plus allocator size |
| KeyValues3 (compiled keyvalues3.cpp) | 1 (Jul 2025) | CEntityKeyValues, DispatchSpawn with keyvalues | round trip; needs an engine entry point |
| Utl containers (CUtlVector memory, RBTree, TSHash) | 1 (Jul 2025) | schema system and everything else | covered by the schema self-test |
| Schema system's own structs | 1 (Jan 2026 headers) | every schema field (core) | self-test on known class/field pairs |
| CGlobalVarsBase | 0 measured | time, tick, map name, max players | sanity on the first frame |
| CCheckTransmitInfoHack (pad 568) + managed CCheckTransmitInfo | 1 (Jul 2025) | OnCheckTransmit | player slot already comes from gamedata; displacement taken from code, or sanity on first call |
| CNetworkStateChangedInfo | 1 (Jul 2025) | SetStateChanged, networked setters | fingerprint of the called function only (weak) |
| CTakeDamageInfo hit group (gamedata offset, then raw +16, +56) | 2 (Jul and Aug 2025) | GetHitGroup | displacement taken from code |
| EmitSound_t / SndOpEventGuid_t | 1 (Oct 2025) | EmitSound | fingerprint of EmitSoundFilter |
| CEntityIOOutput / connections (13 raw offsets) | 0 since Dec 2023 | HookEntityOutput, connections | schema gives only CEntityIOOutput size 24; fingerprint |
| Trace (Ray/GameTrace, Pack=1), CCSNavArea, CustomHud structs | 0 (added in 2026) | raytrace, nav, custom HUD APIs | fingerprint |
| CServerSideClient / CNetworkGameServerBase (SDK) | covered by spec B's slot checks | player manager | round trip on connect |

Tally: about 4 layouts can be read from the schema, 5 can be self-tested at boot, the rest only by fingerprint.

**5. Backtest.**
- Method: `e_split.py` on top of `specsplit/split.py`'s A+B+C result. Per incident it records whether CounterStrikeSharp's own link broke, whether a struct changed, and Metamod's own outage hours, which are the floor while loading through Metamod.
- **Assumption kept from G1:** with spec C's kill switch, IGameSystem and semantic-change items leave the server up with the feature off.

| On top of A–C | Outage | With D |
|---|---|---|
| none | 364.0 h | 364.0 h |
| tier0 at runtime | 298.3 h | 255.3 h |
| struct checks | 300.2 h | 254.7 h |
| both | **156.7 h** | **0 h** |

- **Model correction (applied):** G1 had no link item on AG2 (backtest incident 32), but v1.0.365 fails to link (`ThreadAtomicNotifyOne`). AG2's link item was added to the G1 model on 2026-12-03 from E01; the table above is the corrected run. Before it: A–C 329.0, tier0 288.3 (255.3 with D), structs 265.2 (219.7), both 146.7 (0) h.
- **Pessimistic case** (the NetworkStateChanged and schema-system checks miss in Jul 2025 and Jan 2026), on the corrected model: both ≈ 251 h, both+D ≈ 181 h.
- Degraded hours are not modelled.

**6. Windows.**
- v1.0.381 `counterstrikesharp.dll` imports 60 names from tier0.dll, the same families, 13 MSVC-mangled. These re-mangle on the same `const` and enum changes.
- A missing import fails `LoadLibrary` for the whole DLL (Metamod issue alliedmodders/metamod-source#279).
- Fix shape: `/DELAYLOAD:tier0.dll` with `__pfnDliFailureHook2` supplying fallbacks, or the same `GetProcAddress` shim.
- Unknown: Windows tier0 export history (no Windows tier0 snapshots or builds archived), and whether Windows breaks coincide with Linux ones.

**Ticket list for spec E:**

| # | Ticket | Size | Risk |
|---|---|---|---|
| 1 | Link guard: CI fails on any tier0 import not in the shim list (`nm -D`, later dumpbin) | S | low |
| 2 | tier0 shim: no `NEEDED` entry on libtier0; 65 symbols as trampolines resolved at load, with lists of alternative names and own fallbacks | M | med: `g_pMemAlloc` must be set before `memoverride`'s `operator new` runs in static init; needs a live boot |
| 3 | Drop `interfaces.a` and `mathlib.a` (own `InterfaceReg`/`CreateInterface`, own `AngleVectors`) | S | low |
| 4 | Own `CUtlString`/`CBufferString`/`CUtlBuffer`/`CSplitString` members | M | med: `CBufferString` crosses the engine boundary in ConVar callbacks |
| 5 | Entity listeners and pooled strings through engine bindings instead of compiled entitysystem.cpp | M | high: new signatures; lock protocol shared with the engine |
| 6 | Layouts read from the schema: identity size and handle, CEntityInstance, pawn component, SubclassID RTTI probe (native and managed) | M | low–med: pawn and VData need live validation |
| 7 | Boot self-tests that turn the Engine Feature off: schema system, ConVarData round trip, CGlobalVars sanity, KV3 round trip | M | med: KV3 needs an engine entry point |
| 8 | Displacement taken from code, or fingerprints, for CheckTransmit info, hit group, EmitSound_t, NetworkStateChanged, EntityIO | L | high: heuristic; no archived build pair contains these changes |
| 9 | Windows tier0.dll via delay-load plus failure hook | M | high: untested, nothing archived |

**Upstream note, E card** (replaces "estimated, not modelled"): Modelled (E/01): tier0 at runtime plus struct checks cut the outage left after A–C from 364 h to 157 h (0 h with Proxy Mode). All 65 tier0 imports can be resolved at runtime; only `g_pMemAlloc` has no fallback.

## Comments

- Resolved (research).
- Built spec-c HEAD 4b76e779 out of tree from the d03 worktree, which is the same commit with submodules present.
- Release binaries came from GitHub releases (read only).
- Scripts: `replay2.py`, `attrib.py`, `soattrib.py`, `e_split.py`; copy `e_split.py` into `research/specsplit/`.
- The backtest reproduces the hand estimate exactly. The new information is measured: which symbols broke, where they came from, how each can be avoided, and the AG2 link item missing from G1.
- 2026-12-03: AG2's link item added to `G1/model.py` (T1/T2 S→U); `split.py` and `e_split.py` rerun (no `--fix32` flag any more). Answer numbers updated to the corrected run.
