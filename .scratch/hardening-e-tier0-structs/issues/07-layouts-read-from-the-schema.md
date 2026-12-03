# 07: Layouts read from the schema

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). E01 ticket 6. Base branch: `hardening/spec-c`.

**What to build:** The layouts the schema already describes are derived at boot instead of compiled in, and every layout becomes a Binding in the Resolution Report, so a layout that can't be derived disables only its Engine Features.

- New Binding outcome for layouts: resolved when derived (or, in 08, when a self-test passes); failed with a new `FailureReason` `LayoutMismatch` otherwise. Engine Features declare layout Bindings in the catalogs (native `engine_features.cpp`, managed `ManagedEngineFeatures.cs`) like any other Binding.
- Derived from the schema, read by native and managed (no managed constant remains):
  - `CEntityIdentity` size (class size, today 0x70) and handle offset (+0x10, checked against the first schema field at 0x14), used by `EntitySystem.cs`;
  - `CEntityInstance` `m_pEntity` (+0x10, `CEntityInstance.cs`);
  - `CPlayerPawnComponent` pawn pointer (+0x38, after `m_pComponentGraphController`@0x30, class size 72), confirmed by a pawn↔services round trip;
  - SubclassID VData pointer (+4, `CBaseEntity.cs`), confirmed by an RTTI probe of the pointed-to object.
- Incidents covered: Feb 2024 (VData +8→+4), Oct 2025 (identity 0x78→0x70), Jan 2026 (pawn +0x30→+0x38).

**Blocked by:** None (can start immediately). In code it is independent of 02–04: different files, and E01 found the two halves independent. It comes after them by priority only, because a link failure stops the core before any layout check can run.

**Status:** ready-for-agent

**Tier:** 0 standalone · must

**Size / risk:** M · low–med. The pawn component and VData derivations need live validation.

- [ ] Doctest: layout Bindings derive from a fake schema; a missing class or field fails them with `LayoutMismatch` and disables exactly their Engine Features
- [ ] Managed API.Tests: an Engine Feature disabled by `LayoutMismatch` reports that reason; entity, pawn and VData accessors use the derived values
- [ ] Archive test: on the current build the derived values equal today's constants
- [ ] Live: entity lookups by index and handle, `*Services.Pawn` and `GetVData` work; the pawn↔services round trip and the VData RTTI probe pass
- [ ] `FailMode: crash` with a core layout Binding failed stops the server after the report
- [ ] Windows builds and behaves as today
