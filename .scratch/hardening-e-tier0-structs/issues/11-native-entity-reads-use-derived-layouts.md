# 11: Native entity reads use the derived entity layouts

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). Proposed by 07's review (07 kept a `shortcut:` in `engine_features.cpp`). Base branch: `hardening/spec-e`.

**What to build:** The core's entity reads stop using the SDK's compiled `CEntityIdentity` layout.
- Three own helpers (instance by index, instance by handle, handle of an instance) read `sizeof(CEntityIdentity)`, `CEntityIdentity::m_EHandle` and `CEntityInstance::m_pEntity` from the Resolution Report.
- Every core caller goes through them: `GetEntityInstance`, `GetEntityIndex`, `GetRefEHandle`, `CHandle::Get`. At 07's review that was 21 call sites in 8 files (`natives_entities.cpp` 5, `natives_voice.cpp` 6, `chat_manager.cpp` 2, `customhudlayout.cpp` 2, `player_manager.cpp` 2 incl. `m_hPlayerPawn().Get()`, `voice_manager.cpp` 2, `natives_raytrace.cpp` 1, `natives_events.cpp` 1), plus the compiled SDK sources `entity2/entitysystem.cpp` / `entityidentity.cpp`.
- `cssharp.entity/lookup` becomes native-owned (same id), so a `LayoutMismatch` disables native callers too: entity natives throw the typed exception; hook paths (voice, chat, player connect, custom HUD) skip with one warning per hook.
- Pawn and VData layouts have no native reader; nothing to do for them.

**Why:** 07 derives the entity layouts and managed reads them, but native still reads through the compiled layout, so an identity layout change (Oct 2025: 0x78→0x70) still breaks native entity reads while the Resolution Report says the feature is disabled. Half the sites are in hooks, where fail-soft needs a per-site decision (skip vs. warn), so it didn't fit in 07.

**Blocked by:** 06 (both touch `entity_system_linux.cpp` / the entity2 sources)

**Status:** resolved (PR #70, merged into `hardening/spec-e` as 6fc9cea4)

**Tier:** 2 add-on · must (proposed)

**Size / risk:** M · med. Per-hook fail-soft semantics; needs live validation.

- [x] No core call into the SDK's compiled entity lookups remains (grep guard in CI)
- [x] Doctest: the helpers over a fake identity chunk with moved layouts; feature disabled → the helpers return the failure
- [x] Live: smoke green; e2e with an identity layout broken: entity natives and hooks fail soft, the server stays up; `FailMode: crash` stops it after the report
- [x] Windows builds and behaves as today (built in CI, not run on a Windows server)

## Comments

- 2026-12-04 (agent): Implemented on `spec-e/11-native-entity-reads-derived-layouts` (base `hardening/spec-e` bc5dff03), draft PR markus-wa/CounterStrikeSharp#70, head 444eb26e (+ 8529fab4: GLOSSARY "tier0 shim" copied from `hardening/plan`).
  - `src/core/entity_layout.{h,cpp}` (pure: by index, by handle, handle of, designer name over a given `EntityLayout`) and `src/core/entity_lookup.{h,cpp}` (core adapter: current report, `LayoutForHook` warn-once). Natives take the layout via `RequireEntityLayout` (typed "Engine Feature cssharp.entity/lookup is disabled (…)" error).
  - `cssharp.entity/lookup` is native-owned (same id, no new public name). It now also needs `CEntityIdentity::m_flags` (GetRefEHandle's EF_IS_INVALID_EHANDLE serial adjustment) and `CEntityIdentity::m_designerName`; managed's declaration unions with it.
  - Disabled behaviour: natives throw (entities, voice, events SetEntityIndex, raytrace filter owner, custom HUD). Hooks skip and warn once each: `player_chat` event and chat triggers, team voice flags (not applied), RunThink button events, HUD clicks, entity output hooks by class name, the Linux name lookup (`CEntityKeyValues::GetEHandle` finds nothing).
  - Guards: Linux no longer defines `CEntitySystem::GetEntityIdentity` nor links `entityidentity.cpp`, so any new compiled lookup (incl. `CHandle::Get`) fails the tier0 link guard. `eng/layouts/entity-reads-guard.sh` (CI step "No compiled entity reads") greps `src/` on every OS; checked to fail on an injected `GetEntityInstance(`.
  - Evidence: doctest 242 pass (`entity_layout_test.cpp` 5 cases / 39 assertions); API.Tests 351, `EngineFeature` enum regen no diff; live smoke 274/0/4, `LayoutTests` 11/11 (native == managed lookups for the pawn); `layouts.sh` with the identity self-test forced failed: only `cssharp.entity/lookup` disabled, 64 entity-dependent smoke tests fail, none crash, "skipping player button events" logged once, server stays up; with `FailMode: crash` fatal after the self-test, exit 1; other `layouts.sh` cases and `entity-lifecycle.sh` ok; CI green first try incl. build_windows.
  - Deviations:
    - Also moved the designer-name reads (`GetDesignerName`, entity output hooks) and the Linux name lookup: same compiled `CEntityIdentity`, not in the ticket's 21-site list.
    - The ticket's "player connect" hook has no entity read at base; the player hook moved is RunThink (button events).
    - Voice natives: added the missing `return` after "Invalid sender" / missing player (null deref before).
    - Windows: same lookups; the identity self-test isn't run there (NotRun → feature available), so behaviour is as today. Its name lookup still uses the compiled `CEntityIdentity` (`shortcut:` in `CMakeLists.txt`).
    - `shortcut:` the identity chunk array (`CEntitySystem::m_EntityList`) is still read at its compiled offset, as managed does (`entity_lookup.h`).
  - Open for Markus: managed `EntitySystem` ignores `m_flags` (no EF_IS_INVALID_EHANDLE adjustment) while native now matches the SDK; align managed? The managed command listener (`BasePlugin` → `GetEntityFromIndex`) now throws while lookup is disabled (before: a wrong read).
- 2026-12-04 (review agent): Review + fix round on #70, head 58193d35 (fixes 4665ea49 + test fix 58193d35; base bc5dff03 unchanged). Merged into `hardening/spec-e` as 6fc9cea4.
  - Fixed (decision 2): player commands while `cssharp.entity/lookup` is disabled threw per command in the `AddCommandListener` wrapper and `CommandManager` (caught by FunctionReference, logged as error + stack each time). `ListenerEngineFeatures.CanResolveCommandCaller` now skips the handler for player-issued commands with one warning per handler kind and plugin; never a null caller (that would look console-issued and skip permission checks); console commands run. 2 API.Tests. A plugin's own `NativeAPI.GetEntityFromIndex` still throws the typed error.
  - Fixed: the tier0 link guard told a dev adding `CHandle::Get`/`GetEntityInstance` to add a tier0 shim row; it now names undefined `CEntitySystem::GetEntityIdentity` as a compiled entity read and points at `core/entity_lookup.h` (both guards verified by injection).
  - `shortcut:` on `LayoutForHook`: the warn-once flags outlive `meta unload` (the core image is NODELETE via STB_GNU_UNIQUE).
  - Decision 1, managed m_flags: not observable. Measured live, 393 handles (all alive entities plus every entity through OnEntityCreated/Spawned/Deleted during a bot join and a prop's whole life), 0 identities flagged EF_IS_INVALID_EHANDLE, 0 native/managed mismatches (re-runs 379 and 373, same). Managed stays unchanged; live test `LayoutTests.NativeAndManagedHandles_AgreeOnEveryEntity` fails first if a build ever flags one. Follow-up only then (S · low, not ticketed).
  - Checked, no change: layout reads on hook paths are thread-safe (atomic report pointer, reports never freed, hooks on the game thread); about 10 hash lookups per read, as ADR-0002's "callers do not cache"; entity_layout + entity_lookup + RequireEntityLayout is the smallest seam.
  - Verified on 58193d35: sniper build, doctest 267/0, API.Tests 353, tier0 link guard and entity reads guard clean, live smoke 275/0/4 (LayoutTests 12/12), `layouts.sh` all 8 cases (lookup disabled: server up, "skipping player button events" and "skipping entity output hooks by class name" once each; `FailMode: crash`: exit 1), `entity-lifecycle.sh` ok, CI green.
  - Follow-ups: managed listeners and event handlers with entity args while lookup is disabled → 14; upstream `OutputKey_t(classname, "*")` never pushed in `DetourFireOutputInternal` → 15. Not ticketed (advisory): a shared `entities::SlotOf` for the 3 "slot of controller" copies (voice natives, custom HUD natives, chat), S · low.
