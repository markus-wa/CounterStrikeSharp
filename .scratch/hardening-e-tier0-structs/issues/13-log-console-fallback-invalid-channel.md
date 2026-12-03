# 13: `LOG_CONSOLE` fallback passes an invalid channel to tier0's `LoggingSystem_Log`

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (tier0 shim). Found in 03's review (finding S2, skipped there).

**Problem:** In 03's shim table, the data rows `LOG_CONSOLE` and `LOG_GENERAL` fall back to -1, and `LoggingSystem_Log` / `LoggingSystem_IsChannelEnabled` fall back to stdout, each row on its own. If a game update drops `LOG_CONSOLE` but keeps `LoggingSystem_Log`, the core calls tier0's real `LoggingSystem_Log` with channel -1, an invalid channel. Latent: it happens only on that partial removal, and today every row resolves by its first name.

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** S · low. The fix couples rows (a channel that fell back forces the logging functions to fall back too), which the table doesn't express today.

- [ ] Doctest: with `LOG_CONSOLE` missing and `LoggingSystem_Log` present (fake table), console logging goes to the fallback, never to tier0 with channel -1
