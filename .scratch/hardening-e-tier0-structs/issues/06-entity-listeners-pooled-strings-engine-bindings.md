# 06: Entity listeners and pooled strings through engine bindings

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Entity listeners and pooled strings through engine bindings). E01 ticket 5. Base branch: `hardening/spec-c`.

**What to build:** The core stops compiling the SDK's `CEntitySystem` listener and pooled-string code (`entity2/entitysystem.cpp`) and calls the engine's own functions instead, bound as Gamedata signatures.

- New core Bindings (signatures, Linux and Windows) for the engine functions that add/remove an entity listener and allocate/find a pooled string; declared in the native Engine Feature catalog. Reuse an existing Engine Feature where one fits; otherwise add ids for entity listeners and pooled strings (names are permanent).
- A failed Binding disables only those Engine Features (spec A's fail-soft path); the server stays up.
- Removes the `CAtomicMutex::AcquireLock` and `ThreadAtomicNotifyOne` rows from 03's table and the hard-coded listener-vector layout (Dec 2024, Jan 2026).
- Windows: if the Windows signatures can't be verified live, Windows keeps the compiled path for now and the ticket says so.

**Blocked by:** 03

**Status:** ready-for-agent

**Tier:** 2 add-on · must

**Size / risk:** M · high. New signatures; the lock protocol is shared with the engine, so we must call the engine's functions rather than reimplement the lock.

- [ ] `entitysystem.cpp`'s listener and pooled-string code is no longer compiled (Linux); 03's table has no `CAtomicMutex`/`ThreadAtomicNotifyOne` rows
- [ ] The new signatures match exactly once on the current build (archive test) and appear in the Resolution Report
- [ ] Doctest/e2e: a blanked signature (Kill Switch) disables only the listener or pooled-string Engine Feature; the server stays up
- [ ] Live: `OnEntityCreated`/`OnEntitySpawned`/`OnEntityDeleted`, `AcceptInput` with a targetname, and pooled-string setters behave as on the base, across a map change
- [ ] Windows builds; behaviour as today or as stated above
