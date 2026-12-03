# 11: Native entity reads use the derived entity layouts

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). Proposed by 07's review (07 kept a `shortcut:` in `engine_features.cpp`). Base branch: `hardening/spec-e`.

**What to build:** The core's entity reads stop using the SDK's compiled `CEntityIdentity` layout.
- Three own helpers (instance by index, instance by handle, handle of an instance) read `sizeof(CEntityIdentity)`, `CEntityIdentity::m_EHandle` and `CEntityInstance::m_pEntity` from the Resolution Report.
- Every core caller goes through them: `GetEntityInstance`, `GetEntityIndex`, `GetRefEHandle`, `CHandle::Get`. Today that is 21 call sites in 8 files (`natives_entities.cpp` 5, `natives_voice.cpp` 6, `chat_manager.cpp` 2, `customhudlayout.cpp` 2, `player_manager.cpp` 2 incl. `m_hPlayerPawn().Get()`, `voice_manager.cpp` 2, `natives_raytrace.cpp` 1, `natives_events.cpp` 1), plus the compiled SDK sources `entity2/entitysystem.cpp` / `entityidentity.cpp`.
- `cssharp.entity/lookup` becomes native-owned (same id), so a `LayoutMismatch` disables native callers too: entity natives throw the typed exception; hook paths (voice, chat, player connect, custom HUD) skip with one warning per hook.
- Pawn and VData layouts have no native reader; nothing to do for them.

**Why:** 07 derives the entity layouts and managed reads them, but native still reads through the compiled layout, so an identity layout change (Oct 2025: 0x78→0x70) still breaks native entity reads while the Resolution Report says the feature is disabled. Half the sites are in hooks, where fail-soft needs a per-site decision (skip vs. warn), so it didn't fit in 07.

**Blocked by:** 06 (both touch `entity_system_linux.cpp` / the entity2 sources)

**Status:** ready-for-agent

**Tier:** 2 add-on · must (proposed)

**Size / risk:** M · med. Per-hook fail-soft semantics; needs live validation.

- [ ] No core call into the SDK's compiled entity lookups remains (grep guard in CI)
- [ ] Doctest: the helpers over a fake identity chunk with moved layouts; feature disabled → the helpers return the failure
- [ ] Live: smoke green; e2e with an identity layout broken: entity natives and hooks fail soft, the server stays up; `FailMode: crash` stops it after the report
- [ ] Windows builds and behaves as today
