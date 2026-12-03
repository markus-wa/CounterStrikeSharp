# tier0 resolved at runtime, struct layouts checked at boot

Spec E is in scope. The core has no `NEEDED` entry on `libtier0.so` and no undefined tier0 symbol: each tier0 symbol it uses is defined in-tree, either as own code or as a trampoline resolved once at load by `dlsym` against the already-loaded tier0, with a list of alternative names and, where possible, an own fallback. Each hard-coded engine struct layout becomes a Binding checked by a Layout Check: read from the schema system at boot where the schema describes it, otherwise confirmed by a boot self-test. A layout that can't be derived or fails its self-test fails its Binding with `LayoutMismatch`, and spec A's fail-soft path disables only the Engine Features that depend on it (ADR-0002).

**Amends ADR-0001 and ADR-0005.** Both left "`dlsym` for tier0, extracted struct layouts" out as part of the ideal stack, and ADR-0005 named them as what would actually move outage hours. E01 measured them (`.scratch/hardening-e-tier0-structs/research/findings.md`):

- All 4 documented CounterStrikeSharp load failures (Armory Oct 2024, Jul 2025, AG2 Apr 2026, Jul 2026) were tier0 imports, and the shim would have avoided all 4. 3 of the 20 tier0 symbols ever removed only changed name, which one alternative name fixes.
- 0 tier0 symbols are unavoidable as link-time imports. Only `g_pMemAlloc` has no fallback.
- Modelled outage left after A–C: 364 h, down to 252.1 h with E's must set (tickets 02–08), 156.7 h with the deferred ticket 09 too, and 0 h with spec D on top (corrected backtest: AG2's link item added 2026-12-03).

Both halves ship incrementally, so the reason the ideal stack was left out (a rewrite that can't be upstreamed) doesn't apply to them. ADR-0001's upstream-shaped constraint stays: one item per PR, plugin API additive only, no dependency on fork-only code.

## Considered Options

- **Leave tier0 and struct layouts uncovered** (status quo per ADR-0001): every outage hour left after A–C comes from these two. A link break stops the core before fail-soft can run; a layout change reads garbage and crashes the server.
- **Compile against fewer SDK headers only**: removes some imports, but the core still has a `NEEDED` entry on tier0, so any remaining symbol that Valve removes or re-mangles still fails the load, and the next header change can add one back unnoticed (as `g_bUpdateStringTokenDatabase` did). It does nothing for struct layouts.
- **Full "no compiled engine headers" rewrite**: still out. Own ConVar, KeyValues3 and entity-system code would still have to match the engine's layouts, so it moves the layout risk instead of removing it, and it can't ship one item per PR. The shim gets the same link independence; the compiled SDK code stays and is checked, not replaced.

## Consequences

- The CI link guard is mandatory: the build fails on any tier0 import not in the shim list, and, once the shim lands, on any `NEEDED` entry on `libtier0.so`. Without it, SDK header code brings imports back silently.
- A new Binding failure reason, `LayoutMismatch` (native and managed, additive). Plugins see an Engine Feature disabled by it like any other disabled Engine Feature; `FailMode: crash`, Required Engine Features and the Kill Switch apply unchanged.
- A missing tier0 symbol with no fallback makes the core refuse to start, with one log line naming the symbol and every name tried. That is a loader-level failure under ADR-0002 and no worse than today's linker error: the server keeps running without CounterStrikeSharp.
- Windows is deferred: it keeps its static tier0 import until a delay-load ticket, because there is no Windows build archive to test against. It must still build and fail soft.
- Layouts with no schema entry and no cheap self-test (CheckTransmit info, hit group, EmitSound_t, NetworkStateChanged, EntityIO connections) are protected only by the Kill Switch until ticket 09.
- Alternative tier0 names are compiled in; carrying them in Gamedata is a later option.
