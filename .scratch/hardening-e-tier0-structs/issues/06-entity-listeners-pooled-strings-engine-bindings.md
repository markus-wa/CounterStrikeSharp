# 06: Entity listeners and pooled strings through engine bindings

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Entity listeners and pooled strings through engine bindings). E01 ticket 5. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** The core stops compiling the SDK's `CEntitySystem` listener and pooled-string code (`entity2/entitysystem.cpp`) and calls the engine's own functions instead, bound as Gamedata signatures.

- New core Bindings (signatures, Linux and Windows) for the engine functions that add/remove an entity listener and allocate/find a pooled string; declared in the native Engine Feature catalog. Reuse an existing Engine Feature where one fits; otherwise add ids for entity listeners and pooled strings (names are permanent).
- A failed Binding disables only those Engine Features (spec A's fail-soft path); the server stays up.
- Removes the `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne` rows from 03's table and the hard-coded listener-vector layout (Dec 2024, Jan 2026).
- Windows: if the Windows signatures can't be verified live, Windows keeps the compiled path for now and the ticket says so.

**Blocked by:** 03

**Status:** resolved (PR #61, merged into `hardening/spec-e` as bc5dff03)

**Tier:** 2 add-on · must

**Size / risk:** M · high. New signatures; the lock protocol is shared with the engine, so we must call the engine's functions rather than reimplement the lock.

- [x] `entitysystem.cpp`'s listener and pooled-string code is no longer compiled (Linux); 03's table has no `CAtomicMutex`/`ThreadAtomicNotifyOne` rows
- [x] The new signatures match exactly once on the current build (archive test) and appear in the Resolution Report
- [x] Doctest/e2e: a blanked signature (Kill Switch) disables only the listener or pooled-string Engine Feature; the server stays up (listener feature only: there is no pooled-string Binding, see below)
- [x] Live: `OnEntityCreated`/`OnEntitySpawned`/`OnEntityDeleted`, `AcceptInput` with a targetname, and pooled-string setters behave as on the base, across a map change
- [x] Windows builds; behaviour as today or as stated above (Windows keeps the compiled SDK path, `shortcut:`)

## Comments

- 2026-12-03 (agent): Implemented on `spec-e/06-entity-listeners-pooled-strings` (base `hardening/spec-e` 252f25c7, E08 4f5b6187 merged in), draft PR markus-wa/CounterStrikeSharp#61.
  - Linux no longer compiles `entity2/entitysystem.cpp`. `src/core/entity_system_linux.cpp` holds only what the core links: the SDK's `GameEntitySystem`, `GetEntityIdentity` ×2 and `FindClassByName`; `Add/RemoveListenerEntity` call the engine through new signature Bindings; `FindFirstEntityHandleByName` scans the active entities' names.
  - Removed: tier0 shim rows `CAtomicMutex_AcquireLock` and `ThreadAtomicNotifyOne`, and the hard-coded listener-vector layout (0x2150).
  - Bindings `CGameEntitySystem_AddListenerEntity` (11 callers) and `CGameEntitySystem_RemoveListenerEntity` (10 callers), each matching once on 9 archived builds (1.41.8.1 to 1.42.0.1), behind the new Engine Feature `cssharp.entity/lifecycle-events`. The listener is added only while the feature is available; managed OnEntityCreated/Spawned/Deleted/ParentChanged warn once when it is disabled.
  - Deviations:
    - No pooled-string Binding: the engine has no standalone FindPooledString (inlined into the by-name iterator, 29 callers), AllocPooledString has no core caller, and the core's only use (`GetEHandle` of a name) is now a name scan. Schema string setters were never pooled (`strdup`).
    - Windows keeps the compiled SDK path and declares the feature with no Bindings (`shortcut:`): no server.dll to verify signatures against; `windows.json` unchanged.
  - Evidence: doctest 241 pass (new Kill Switch doctest, new archive test); API.Tests 351; tier0 link guard clean; live smoke 268/0/4 on 1.42.0.1 (new tests: lifecycle events once for a named entity, found by name and killed by `AcceptInput`, listeners after `changelevel`, the CUtlSymbolLarge setter); E08 entity Layout self-tests pass through the engine-bound listener; `layouts.sh` ok; live Kill Switch disables only lifecycle-events and the server stays up.
  - Data PR markus-wa/cssharp-gamedata#1 for the signatures, merged by Markus.
- 2026-12-03 (agent, review round): Reviewed PR #61 on Standards, Spec and Simplicity; head b8f3b99f (fix a82c48c3 + merge of `hardening/spec-e` 78790310, E05). Merged into `hardening/spec-e` as bc5dff03.
  - Fixed:
    - With lifecycle-events disabled the entity Layout self-tests stayed pending forever; now reported `not run (cssharp.entity/lifecycle-events is disabled)`, like ConVarData without convar-find.
    - Name scan vs the engine's pooled lookup: a live test shows that of two same-named entities GetEHandle finds the most recently named, also upper-cased (the engine's pool is case-insensitive), as the engine does. `shortcut:` narrowed to an entity renamed after a newer one took the name.
    - The Kill Switch e2e run is committed as `eng/e2e/cases/entity-lifecycle.sh`.
    - E05 merge conflicts in `tier0_shim.h` / `tier0_archive_test.cpp`: both tickets' row removals kept; the archive test's last Alternative check (ThreadAtomicNotifyOne) dropped.
  - Checked, no change: engine Add/Remove are plain `(this, listener)` calls that dedupe themselves, no lock involved; Add and Remove share one Engine Feature and signature results never change after load, so a listener is never added without a working Remove; Windows shows the feature available (no Bindings), a Kill Switch can still disable it.
  - Verified at b8f3b99f: sniper build and link guard clean; doctest 261 pass, and the `contract:` archive test (hardening-b ticket 12) now passes too; API.Tests 351; live smoke 273/0/4; `entity-lifecycle.sh` ok (only the 4 entity-listener smoke tests fail, server stays up through changelevel); `layouts.sh` 6/6; CI green.
  - Open for Markus: the Engine Feature name `cssharp.entity/lifecycle-events` is permanent once released (review: keep it).
