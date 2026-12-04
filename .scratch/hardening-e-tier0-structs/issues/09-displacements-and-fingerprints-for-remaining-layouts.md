# 09: Displacements and fingerprints for the remaining layouts

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks, Out of Scope). E01 ticket 8. Base branch: `hardening/spec-e` (off `hardening/spec-c`).

**What to build:** Checks for the layouts with no schema entry and no cheap self-test: CheckTransmit info (`CCheckTransmitInfoHack`, managed `CCheckTransmitInfo`), hit group in `CTakeDamageInfo`, `EmitSound_t`/`SndOpEventGuid_t`, `CNetworkStateChangedInfo`, EntityIO connections (13 raw offsets); later trace, nav and HUD structs. Each as a layout Binding (07): a displacement read from an anchored accessor's code, or a fingerprint of a function that reads the struct.

**Blocked by:** 07, 08

**Status:** needs-triage (deferred)

**Tier:** later

**Size / risk:** L · high. Heuristic: displacement extraction and fingerprints can be silently wrong, and no archived build pair contains these changes, so nothing can validate them offline. Revisit when the build archiver (M) has a pair with one of these changes, or when a Kill Switch for them proves too slow.

- Backtest: without this ticket Jul 2025 and Oct 2025 stay down; both halves leave ≈ 252 h instead of 156.7 h (spec Backtest).

- [ ] Triage: decide per layout between displacement, fingerprint, or Kill Switch only

## Comments

- 2026-12-04 (agent): From the spec E review (16): an optional `m_EntityList` Layout Binding is a candidate for this ticket (S, low).
