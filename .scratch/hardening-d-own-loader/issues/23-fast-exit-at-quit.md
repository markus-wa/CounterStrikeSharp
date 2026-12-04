# 23: Leave the process without tier0's heap teardown at quit

Spec: `.scratch/hardening-d-own-loader/spec.md`. Follows from ticket 20 (diagnosis: `tmp/d20-report.md`, merged as #83).

**What to build:** Quits with CounterStrikeSharp loaded sometimes hang in `exit()` → `_dl_fini` → a libtier0 static destructor that spins while tearing down the engine's mimalloc heap (a thread-free list that loops back on itself). The .NET runtime allocates on that heap (coreclr's `operator new` binds to libengine2's, which calls tier0's `g_pMemAlloc`) from threads still alive at exit. Make the core end the process without that teardown once the server has shut down. Candidate: register `on_exit` before the .NET host starts, keep the core loaded (RTLD_NODELETE), and have the handler run `fflush(NULL)` then `_exit(status)`. Then fail the e2e cases on exit 137 at quit instead of noting it.

**Blocked by:** None

**Status:** resolved (PR #91, merged into `hardening/spec-d` as ada2cf3a, forwarded to `hardening/release-abcde` d8662e64; in `v1.0.381-hardening.3`)

**Tier:** later

**Size / risk:** M · med. It skips every later destructor (engine, Metamod, maybe .NET's ProcessExit log flush) and changes exit behaviour for every operator. Needs live validation: ~50+ heavy-suite runs per arm, both modes (local hang rate ~1.5%, history ~12%).

- [x] Live check: does .NET's ProcessExit (CSS log flush) run before an early `on_exit` handler? (it never runs at the engine's exit(), with or without the fast exit: control build)
- [x] Fast exit behind the core, exit status preserved
- [x] Heavy-suite validation before/after, both modes; e2e quit checks fail on 137 (fail on 137: done in #91; validation: 8 lanes, heavy load, hangs Plugin 22/24 → 0/23, Proxy 21/24 → 0/23, comment below)

## Comments

- 2026-12-04 (main): Not in hardening.2 (`.scratch/incremental-hardening/issues/02-fork-releases.md`): the quit hang stays a known limit in its release notes. Size M · med unchanged (live validation needed).
- 2026-12-04 (agent): Draft PR markus-wa/CounterStrikeSharp#91 (`spec-d/23-fast-exit-at-quit`, head ce844850, CI green). `src/core/fast_exit.{h,cpp}` (Linux): `InstallFastExit()` in `Core::Start` right before .NET init (on_exit + `dlopen(self, NOLOAD|NODELETE)`), `ArmFastExit()` at the end of `Core::Stop`; the handler, once armed, runs `fflush(NULL); _exit(status)`. Unarmed (exit before the core stopped, e.g. after `meta force_unload`) exit() runs in full. Native doctest (fork-based, fast_exit.cpp built as a shared lib so the pin works): armed: later handlers run, earlier skipped, stdio flushed, status 7 kept; unarmed: all run. Live: LD_DEBUG=files shows 63 `calling fini` at exit on spec-d (tier0 and core included), 0 on the branch in both modes; console tail after `CNetworkSystem::Shutdown()` identical; a SourceTV demo open at quit is completed before exit(); `quit` exits 0. .NET's ProcessExit does not run at the engine's exit() even without the fast exit (control build with a log line in the handler: never logged), so no managed flush is lost; Serilog file sinks write per event. e2e: run.sh fails a server still running 15 s after quit (exit 6, after the checks), adds `quit_seconds` and `--port`; coexistence fails on any non-zero quit exit; meta-unload notes 137/139 after force_unload (139 seen once, the core never stops there, so no fast exit). suite.sh --lanes 2: meta-unload, coexistence, write-path, proxy-mode, fail-mode pass; kill-switch fails on base too (bundled gamedata stamped 11288028 vs e2e server 11268945, carried-forward text in the kill line; routed to main). Validation script: `tmp/d23-validate.sh` (lanes, early stop by Fisher test, cap 50).
- 2026-12-04 (agent): `tmp/d23-validate.sh` now runs under the quit A/B's heavy load by default (LOAD=heavy: CSharspy with failing healthcheck, QuitLoad, 10 bots, 30 s settle, mmsource git1494) and judges a hang as the A/B does (alive 12 s after `CNetworkSystem::Shutdown()`; run.sh's rc 6 as backstop). Proof `--lanes 2`, N=1 (tmp/d23-validate/proof-heavy-lanes2): both plugins load on base and d23 in both modes; base hung (137) in plugin and proxy, d23 clean in both (quit 0 s). Large run not started: `LOAD=heavy nohup bash tmp/d23-validate.sh --lanes 8 50 tmp/d23-validate/heavy-8lanes`. Full report: tmp/d23-report.md.
- 2026-12-04 (agent, review): Review of #91 (head ce844850) on standards, spec and simplicity. Pushed b55d133a on top: run.sh `send` writes in a subshell, so a console write to a server that already died no longer kills run.sh with SIGPIPE (the validation's rc 141 run, d23 plugin round 3: the server segfaulted mid-load, then `send status` killed run.sh); suite.sh passes each lane its own `--port` (28800+20(K-1)..+19); fast-exit comments corrected (.NET's ProcessExit never runs at the engine's exit(), so placement does not "keep" it) and two `shortcut:` notes (never armed without a core stop; fflush(nullptr) takes every stream lock, a thread blocked in a stdio read blocks it: glibc 2.31 exit() does not lock, 2.44 does). Product code: comments only, so the running validation against ce844850 stays valid. Native doctest mutation-checked (no flush, never armed: both fail). Full review: tmp/d23-review.md.
- 2026-12-04 (main): Resolved, in hardening.3. #91 (head b55d133a) merged into `hardening/spec-d` as ada2cf3a, forwarded to `hardening/release-abcde` d8662e64.
  - Why it became required: ticket 20 reframed by the quit A/B (comment there). Under production-like load hardening.2 hangs on 82% of quits (9/11); upstream v1.0.381 never hangs because it segfaults (139) earlier in exit (ticket 24). So PGL-ESPORTS/esportal-monorepo#1462 waited for hardening.3 (Markus).
  - Validation (`tmp/d23-validate.sh --lanes 8`, heavy load: CSharspy with a failing healthcheck, QuitLoad, 10 bots, Metamod 1494; hang = alive 12 s after `CNetworkSystem::Shutdown()`; one-sided Fisher, early stop):

    | Mode | Before (hangs) | After (hangs) | p | Exit time |
    | --- | --- | --- | --- | --- |
    | Plugin | 22/24 | 0/23 | 1.9e-11 | ~15 s → ~1 s |
    | Proxy | 21/24 | 0/23 | 1.6e-10 | ~15 s → ~1 s |

    Before = #91's base on `hardening/spec-d`; its hangs were killed by run.sh 15 s after quit. One after-run (Plugin round 3) is not judged: the server segfaulted mid-load and run.sh died of SIGPIPE (rc 141), fixed in the review (b55d133a).
  - Known limit (in the hardening.3 release notes): after `meta force_unload`, or a start that fails after .NET started, the fast exit is never armed and exit runs in full as before (may hang; after force_unload it also crashes, ticket 26). Linux only.
  - Decision: after a mid-run `meta unload` that stops the core while the process lives, the fast exit stays armed: .NET can't be unloaded, so the heap hazard remains.
  - The `fflush(NULL)` stdio-lock risk (a thread blocked in a stdio read at exit blocks the flush) stays a `shortcut:` comment in `fast_exit.cpp`, no ticket.
