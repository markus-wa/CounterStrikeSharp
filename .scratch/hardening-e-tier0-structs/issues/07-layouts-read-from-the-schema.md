# 07: Layouts read from the schema

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). E01 ticket 6. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** The layouts the schema already describes are derived at boot instead of compiled in, and every layout becomes a Binding in the Resolution Report, so a layout that can't be derived disables only its Engine Features.

- New Binding outcome for layouts: resolved when derived (or, in 08, when a self-test passes); failed with a new `FailureReason` `LayoutMismatch` otherwise. Engine Features declare layout Bindings in the catalogs (native `engine_features.cpp`, managed `ManagedEngineFeatures.cs`) like any other Binding.
- Derived from the schema, read by native and managed (no managed constant remains):
  - `CEntityIdentity` size (class size, today 0x70) and handle offset (+0x10, checked against the first schema field at 0x14), used by `EntitySystem.cs`;
  - `CEntityInstance` `m_pEntity` (+0x10, `CEntityInstance.cs`);
  - `CPlayerPawnComponent` pawn pointer (+0x38, after `m_pComponentGraphController`@0x30, class size 72), confirmed by a pawn↔services round trip;
  - SubclassID VData pointer (+4, `CBaseEntity.cs`), confirmed by an RTTI probe of the pointed-to object.
- Incidents covered: Feb 2024 (VData +8→+4), Oct 2025 (identity 0x78→0x70), Jan 2026 (pawn +0x30→+0x38).

**Blocked by:** None (can start immediately). In code it is independent of 02–04: different files, and E01 found the two halves independent. It comes after them by priority only, because a link failure stops the core before any layout check can run.

**Status:** resolved (PR #55, merged into `hardening/spec-e` as 1aa7aa4f)

**Tier:** 0 standalone · must

**Size / risk:** M · low–med. The pawn component and VData derivations need live validation.

- [x] Doctest: layout Bindings derive from a fake schema; a missing class or field fails them with `LayoutMismatch` and disables exactly their Engine Features
- [x] Managed API.Tests: an Engine Feature disabled by `LayoutMismatch` reports that reason; entity, pawn and VData accessors use the derived values
- [x] Archive test: on the current build the derived values equal today's constants (committed schema dump 1.41.9.3; 1.42.0.1 covered live)
- [x] Live: entity lookups by index and handle, `*Services.Pawn` and `GetVData` work; the pawn↔services round trip and the VData RTTI probe pass
- [x] `FailMode: crash` with a core layout Binding failed stops the server after the report
- [x] Windows builds and behaves as today (CI build_windows; not run on a Windows server)

## Comments

- 2026-12-03 (agent): Implemented on `spec-e/07-layouts-read-from-the-schema` (base `hardening/spec-e` 88dd5b4f), draft PR markus-wa/CounterStrikeSharp#55, commit 5c8f2c7d.
  - Layout Bindings (`BindingKind::Layout`, library `server`), derived at boot from the server schema by pure functions in `src/core/layouts.{h,cpp}`; failure → `FailureReason::LayoutMismatch` (managed `BindingFailureReason.LayoutMismatch = 13`).

    | Binding | Derivation | 1.42.0.1 | Engine Feature |
    |---|---|---|---|
    | `sizeof(CEntityIdentity)` | class size | 0x70 | `cssharp.entity/lookup` |
    | `CEntityIdentity::m_EHandle` | first field − 4, right after `m_pInstance`/`m_pClass` | 0x10 | `cssharp.entity/lookup` |
    | `CEntityInstance::m_pEntity` | schema field (a SchemaField Binding after review) | 0x10 | `cssharp.entity/lookup` |
    | `CPlayerPawnComponent::m_pPawn` | end of `m_pComponentGraphController`, 8-aligned, inside class | 0x38 | `cssharp.player/services-pawn` |
    | `CBaseEntity::m_nSubclassID.m_pVData` | end of `m_nSubclassID` aligned to 8, filling the hole to the next field (relative) | 4 | `cssharp.entity/vdata` |

  - Managed: `EntitySystem` (lookups, raw handle), `CEntityIdentity.EntityHandle`, `CPlayerPawnComponent.Pawn`, `CBaseEntity.GetVData` read the derived values and throw `EngineFeatureUnavailableException` when their feature is disabled; no managed layout constant remains. New public enum members (additive, ApiCompat clean): `BindingKind.Layout`, `BindingFailureReason.LayoutMismatch`, `EngineFeature.EntityLookup/PlayerServicesPawn/EntityVData`.
  - Evidence: native doctest 193 pass (`layouts_test.cpp`: fake schema derivations, the 3 incidents, missing class/field → `LayoutMismatch` disabling exactly the dependent features); archive test on the committed schema dump derives 0x70/0x10/0x10/0x38/4; managed API.Tests 342 pass; live smoke (1.42.0.1) 267/0/4, `LayoutTests` 11/11, schema-read value == old constant for all 5; live field missing (`eng/e2e/cases/layouts.sh`): only `cssharp.player/services-pawn` disabled, server up; live `FailMode: crash`: report, then fatal line, exit 1 before plugins load; link guard 64 imports, none new; CI all green first try.
  - Deviations:
    - The archive test uses the committed schema dump (1.41.9.3): the cs2-builds archive has no schema dumps.
    - Pawn↔services round trip and VData RTTI probe are live tests (NativeTestsPlugin `LayoutTests`), not boot checks; 08 promoted them to self-tests.
    - Native keeps the SDK's compiled entity reads (`GetEntityInstance`, `GetEntityIndex`, `GetRefEHandle`); marked `shortcut:` in `engine_features.cpp`. Native derives and reports; managed consumes. Follow-up: ticket 11.
- 2026-12-03 (agent, review round): PR markus-wa/CounterStrikeSharp#55, fix 57e07c7b. Merged into `hardening/spec-e` (merge 1aa7aa4f); spec PR #53 spec-e→spec-c.
  - Fixed:
    - `EngineFeature.EntityVdata` → `EntityVData` (generator part map; id `cssharp.entity/vdata` and value unchanged; never released).
    - `CEntityInstance::m_pEntity` is a SchemaField Binding: it is a schema field, not a layout (GLOSSARY: a Layout Check is "outside the schema fields"). It fails as `SchemaFieldMissing` now.
    - Identity-handle and VData derivations check both sides of their hole: `LayoutMismatch` if an unlisted member could sit there; the class end bounds the VData hole.
    - `shortcut:` marked the three inferred layouts as live-confirmed until 08 (08 removed it). `GetBinding` is allocation-free for the per-use GetVData/Pawn path. Unused `GetBindingOffset` widening reverted.
  - Checked OK: lock-free `EngineFeatures.Current`, the entity-layout cache, spec A/B/FailMode reuse (no parallel mechanism), Windows schema lookup, ApiCompat (additive only).
  - Native compiled entity reads: 21 call sites in 8 files plus the SDK's entity2 sources, half in hooks where fail-soft needs a per-site decision. The `shortcut:` stays; new ticket 11.
  - Engine Feature names `cssharp.entity/lookup`, `cssharp.player/services-pawn`, `cssharp.entity/vdata` merged as proposed (permanent once released).
  - Verified at 57e07c7b: doctest pass (sniper), core build + link guard 64, managed 342, API Release build (ApiCompat) clean, live `layouts.sh` 3/3 (smoke 266/0/4, `LayoutTests` 10/10), CI all green incl. build_windows.
