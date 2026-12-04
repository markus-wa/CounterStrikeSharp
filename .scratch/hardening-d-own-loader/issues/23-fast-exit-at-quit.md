# 23: Leave the process without tier0's heap teardown at quit

Spec: `.scratch/hardening-d-own-loader/spec.md`. Follows from ticket 20 (diagnosis: `tmp/d20-report.md`, merged as #83).

**What to build:** Quits with CounterStrikeSharp loaded sometimes hang in `exit()` → `_dl_fini` → a libtier0 static destructor that spins while tearing down the engine's mimalloc heap (a thread-free list that loops back on itself). The .NET runtime allocates on that heap (coreclr's `operator new` binds to libengine2's, which calls tier0's `g_pMemAlloc`) from threads still alive at exit. Make the core end the process without that teardown once the server has shut down. Candidate: register `on_exit` before the .NET host starts, keep the core loaded (RTLD_NODELETE), and have the handler run `fflush(NULL)` then `_exit(status)`. Then fail the e2e cases on exit 137 at quit instead of noting it.

**Blocked by:** None

**Status:** later

**Tier:** later

**Size / risk:** M · med. It skips every later destructor (engine, Metamod, maybe .NET's ProcessExit log flush) and changes exit behaviour for every operator. Needs live validation: ~50+ heavy-suite runs per arm, both modes (local hang rate ~1.5%, history ~12%).

- [ ] Live check: does .NET's ProcessExit (CSS log flush) run before an early `on_exit` handler?
- [ ] Fast exit behind the core, exit status preserved
- [ ] Heavy-suite validation before/after, both modes; e2e quit checks fail on 137

## Comments

- 2026-12-04 (main): Not in hardening.2 (`.scratch/incremental-hardening/issues/02-fork-releases.md`): the quit hang stays a known limit in its release notes. Size M · med unchanged (live validation needed).
