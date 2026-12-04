# 14: Managed listeners and events with entity args skip with one warning while entity lookup is disabled

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). Found in 11's review (follow-up, not built there). Base branch: `hardening/spec-e`.

**Problem:** While `cssharp.entity/lookup` is disabled (a `LayoutMismatch` on the identity layout), managed listeners and game event handlers that take entity arguments log an error with a stack on every call: building the argument (Activator → `NativeEntity` constructor) throws the typed "Engine Feature cssharp.entity/lookup is disabled" error. FunctionReference catches it, so native and other plugins are unaffected; it is per-call log noise. 11 fixed the same for commands: `ListenerEngineFeatures.CanResolveCommandCaller` skips a player-issued command's handler with one warning per handler kind and plugin.

**What to build:** Listeners and event handlers whose arguments need an entity lookup are skipped while `cssharp.entity/lookup` is disabled, with one warning per handler kind and plugin, the same way as commands. Handlers without entity arguments still run. Never pass a null entity in place of a real one.

**Blocked by:** None (11 is merged)

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** S · low. Managed only; mirrors 11's command path.

- [ ] API.Tests: with lookup disabled, a listener and an event handler with entity args are skipped and warn once; one without entity args runs
- [ ] Live: `layouts.sh` with the identity self-test forced failed logs one warning per handler kind, no per-call errors
