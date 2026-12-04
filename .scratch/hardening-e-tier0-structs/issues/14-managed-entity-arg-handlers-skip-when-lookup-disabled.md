# 14: Managed listeners and events with entity args skip with one warning while entity lookup is disabled

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). Found in 11's review (follow-up, not built there). Base branch: `hardening/spec-e`.

**Problem:** While `cssharp.entity/lookup` is disabled (a `LayoutMismatch` on the identity layout), managed listeners and game event handlers that take entity arguments log an error with a stack on every call: building the argument (Activator → `NativeEntity` constructor) throws the typed "Engine Feature cssharp.entity/lookup is disabled" error. FunctionReference catches it, so native and other plugins are unaffected; it is per-call log noise. 11 fixed the same for commands: `ListenerEngineFeatures.CanResolveCommandCaller` (at the time; this ticket generalised it to `CanBuildEntityArguments`) skips a player-issued command's handler with one warning per handler kind and plugin.

**What to build:** Listeners and event handlers whose arguments need an entity lookup are skipped while `cssharp.entity/lookup` is disabled, with one warning per handler kind and plugin, the same way as commands. Handlers without entity arguments still run. Never pass a null entity in place of a real one.

**Blocked by:** None (11 is merged)

**Status:** resolved (PR #77, merged into `hardening/spec-e` as f465c4c9)

**Tier:** found during the work (from 11's review)

**Size / risk:** S · low. Managed only; mirrors 11's command path.

- [x] API.Tests: with lookup disabled, a listener and an event handler with entity args are skipped and warn once; one without entity args runs
- [x] Live: `layouts.sh` with the identity self-test forced failed logs one warning per handler kind, no per-call errors

## Comments

- 2026-12-04 (agent): Implemented on `spec-e/14-managed-entity-arg-skip` (base `hardening/spec-e` 6fc9cea4, merged up to 9cf1a6b0), draft PR #77, head f9c0094c (feature commit a1466551).
  - `ListenerEngineFeatures.CanResolveCommandCaller` generalised to `CanBuildEntityArguments(features, needsEntityLookup, what, …)` plus `NeedsEntityLookup(Type)` (an entity, or a `GameEvent` with an entity property); 11's two command sites use it with `slot != -1`.
  - `RegisterListener`: entity parameter → call skipped, warned once as `"<listener> listener registered on cssharp.entity/lookup disabled (…); it will never fire"`. `RegisterEventHandler` (and `[GameEventHandler]`): events with an entity field get a wrapper that skips (`"<event> event handler …"`); other events register unchanged. XML docs on both say so.
  - Evidence:

    | Check | Result |
    |---|---|
    | Managed API.Tests | 355 pass (+2: `NeedsEntityLookupOnlyForEntityArguments`, `HandlersWithEntityArgumentsOnDisabledEntityLookupAreSkippedWithOneWarningEach`; command tests moved to the new helper) |
    | Live smoke (layouts.sh derived) | 280 pass / 0 fail / 4 skip; LayoutTests 13/13; new `HandlersWithEntityArguments_SkipOnlyWhileEntityLookupIsDisabled`: OnEntityCreated 2, player_footstep 2, game_message 2 |
    | Live layouts.sh identity self-test forced failed | new test passes (OnEntityCreated 0, player_footstep 0, game_message 2); exactly one warning each for `OnEntityCreated listener` and `player_footstep event handler`; 0 "Error invoking callback"; server up |
    | layouts.sh all 9 cases at f9c0094c / entity-io.sh at 91997fdd | ok / ok |
    | CI PR #77 | all green at 91997fdd; at f9c0094c (merge-only commits since) build_managed, gamedata, clang-format pass, build_linux and build_windows still running at handback |

  - Deviations / decisions:
    - Game events: the event object itself needs no lookup; its entity getters do. "Arguments need an entity lookup" taken as "event type has an entity property" (127 of 272 events, e.g. player_death/spawn/hurt), so those handlers skip entirely while lookup is disabled, also ones that never read an entity field. Alternative (run, catch the typed exception, warn once) keeps those running but lets handlers run halfway; not built.
    - The e2e uses `CSSHARP_FAIL_SELF_TEST` (as 11's case), not a Gamedata kill switch.
    - layouts.sh's "only one feature disabled" count now ignores ` registered on ` warning lines (the new warnings also match `cssharp.X disabled (`).
  - Follow-ups (not built):

    | Ticket | Size | Risk |
    |---|---|---|
    | Entity output hooks (`HookEntityOutput`, activator/caller are entities) still log an error per call while lookup is disabled for `*` class hooks; same skip | S | low |
    | `RegisterEventHandler` of the same handler twice (pre + post) now gets two FunctionReferences for entity events (was one shared, already broken on deregister); pre-existing for listeners | S | low |
- 2026-12-04 (agent, main session): Merged as f465c4c9. Decision recorded: game-event handlers whose event type has an entity field are skipped whole while `cssharp.entity/lookup` is disabled, chosen over running them and catching the typed error with one warning (which leaves handlers half-run). Markus may object; the alternative is S. The two follow-ups above are on the spec's Later list, not ticketed.
