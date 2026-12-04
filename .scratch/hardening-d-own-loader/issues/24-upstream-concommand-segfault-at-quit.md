# 24: Which fork change stops upstream's ConCommand segfault at quit

Spec: `.scratch/hardening-d-own-loader/spec.md`. Follows from the quit A/B (2026-12-04, `tmp/quit-ab/summary.md`, notes `tmp/tracker/quit-ab-notes.md`) and ticket 20.

**What to find:** Under production-like load (CSharspy + thread-pool/GC churn + 10 bots, Plugin Mode, Metamod 2.0.0.1494, CS2 1.42.0.1), upstream v1.0.381 exits 139 on every quit (12/12). The crash is in `exit()`'s handlers: a static `ConCommand::~ConCommand` → `ConCommand::Destroy` in counterstrikesharp.so faults in libtier0+0x15b183 (core `up-1.coreinfo`). v1.0.381-hardening.2 never does (0/11). Instead it reaches `_dl_fini` and hangs in tier0's heap teardown (D20, 9/11). Both builds still contain the ConCommand destructor. Find the fork change that removes the crash, and say whether it was intended. Then decide whether D23's fast exit (which skips these destructors) makes the answer moot, or whether the change hides a real defect that matters with D23 unarmed (crash, early exit, force_unload).

**Blocked by:** None. Live runs wait for D23's 8-lane validation to end (`tmp/d23-validate/heavy-8lanes/summary.md` ends with `VALIDATE DONE`).

**Status:** resolved (analysis only; the fix is ticket 25)

**Tier:** later (found during the work)

**Size / risk:** S · low. Static analysis first (ConCommand registration and teardown, upstream vs fork); bisect over the spec merges only if needed.

- [x] Root cause of upstream's 139 at quit (which static ConCommand, why Destroy faults)
- [x] Fork change that removes it (commit or PR), intended or incidental
- [x] Consequence with D23 unarmed; follow-up ticket if any

## Comments

**2026-12-04 (agent):** Static analysis and the two A/B cores; no live runs. Report: `tmp/d24-report.md`.
- Root cause: the core's static `css_dump_schema` and `css_dump_leaks` ConCommands stay registered (upstream never calls `ConVar_Unregister`). In `exit()` their destructors call the engine CCvar's `UnregisterConCommandCallbacks`, whose command table the engine's cvar shutdown has already emptied: NULL base + index×0x38 → SEGV at 0xb480 (core up-1 registers). Not an allocator mismatch and not the static SDK libraries.
- Fork change: spec B 5702104f "wip: verified ICvar" (PR #36). Incidental. `g_pCVar` became `SlotForwardingCvar`, whose slot lookup reads the core Resolution Report, a static destroyed before the ConCommands (link order). The lookup misses, so the engine call is skipped and the ref is invalidated (h2 core: both handles 0xffff, CCvar mutex free).
- With D23 unarmed this is a use-after-free that is benign by accident. Making the report immortal would bring the crash back. Windows keeps upstream's path. Follow-up proposed: never destroy the two core ConCommands (leaked heap objects), S · low.

**2026-12-04 (main):** Resolved. Decided: no bisect; the static attribution to 5702104f stands. This is the cause of upstream's 139 at quit, which masks ticket 20's hang in upstream (the crash comes earlier in exit). The follow-up is ticket 25 (merged); the force_unload 139 it found is ticket 26.
