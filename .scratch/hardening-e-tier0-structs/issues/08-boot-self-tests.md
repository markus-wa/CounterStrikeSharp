# 08: Boot self-tests that disable the Engine Feature

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks). E01 ticket 7. Base branch: `hardening/spec-c`.

**What to build:** Self-tests for the layouts the core still compiles in, each a layout Binding (07) whose failure disables its Engine Features through spec A's fail-soft path.

- **Schema system:** known class/field pairs resolve with plausible offsets and sizes; this also covers the Utl containers it is built on (Jan 2026 headers). On failure every schema-field Binding fails with `LayoutMismatch`, so schema access throws the typed exception instead of reading garbage.
- **ConVarData:** round trip on known cvars (read through our compiled layout equals the engine's value), plus the allocator's size of an engine-allocated ConVarData against ours. Disables the ConVar and command Engine Features (May 2025, Jul 2025 rewrite).
- **CGlobalVars:** sanity on the first frame (tick count advances, `curtime` monotonic, max clients and map name plausible). Disables `cssharp.server/global-vars`.
- **KeyValues3:** round trip through an engine entry point (Jul 2025). Disables the keyvalues spawn path. Finding the entry point is part of the ticket; if there is none, ship the other three and say so.
- Checks that need a running game (first frame) report late; the Resolution Report shows them pending until then.

**Blocked by:** 07 (the layout Binding and `LayoutMismatch`)

**Status:** ready-for-agent

**Tier:** 2 add-on · must

**Size / risk:** M · med. KV3 needs an engine entry point.

- [ ] Doctest: each self-test fails on a deliberately wrong layout (fake data) and disables exactly its Engine Features
- [ ] Live: all four pass on the current build; a deliberately broken check (debug switch or fake layout) disables only its features, and the server stays up
- [ ] `FailMode: crash` with a failed core self-test stops the server after the report
- [ ] Windows builds; checks that can't run on Windows report "not checked", never fail
