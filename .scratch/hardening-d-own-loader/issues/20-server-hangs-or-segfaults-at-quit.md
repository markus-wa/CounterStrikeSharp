# 20: Server sometimes hangs or segfaults at quit (exit 137 / 139)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Testing Decisions → live matrix). Found in 18 and 11 and their reviews.

**Problem:** At `quit`, the server often doesn't exit cleanly. About 7% of e2e runs exit 137 (hung, killed by run.sh; 45 of ~680 in the local runs history) and about 40% exit 139 (segfault), both after `CNetworkSystem::Shutdown()`. Because of that, the e2e cases judge quit by the line `^CNetworkSystem::Shutdown()$` (meta-unload.sh) or by the last line `...vpost!` (coexistence.sh), not by the exit code. coexistence.sh records such a 137 as a `note:` (`shortcut:` in the script), and the release checklist (`.scratch/hardening-d-own-loader/release-checklist.md`) treats it as a note. (Until ticket 23: since then run.sh fails a server that hangs at quit, and the note applies to hardening.2 and earlier only.)

The hang looks tied to CounterStrikeSharp being loaded (11's review):
- coexistence rows hang in 10 of 20 runs, against about 10% of other harness runs and 0 of 47 runs without CounterStrikeSharp loaded;
- a Plugin Mode repro (fixture `meta unload` + changelevel) hung 1 of 4 times with CounterStrikeSharp and 0 of 4 without; a plain smoke run on e5a945e5 hung too.

So the coexistence 137 note can hide a hang in CounterStrikeSharp's own exit path (static destructors, own-KHook worker joins, .NET). It can't hide one in core stop, Metamod plugin unload or `KHook::Shutdown`, which all print before the last line.

**Next step (done, see Comments):** core-dump a hung server. The repro script `/home/markus/.claude/jobs/3238fb9f/tmp/d11r/repro.sh` found no process: fix its PID match first, then run with `CSS_E2E_CORE=1`, send SIGABRT to the hung PID and read the dump with `coredumpctl gdb`. (18 found that the engine's signal handlers can swallow SIGABRT; if no dump appears, that is the first thing to check.)

**Blocked by:** None

**Status:** resolved (diagnosed; PR #83 only rewrites the e2e quit notes, merged into `hardening/spec-d` as c68fb5b7; the mitigation is ticket 23)

**Tier:** later

**Size / risk:** M · med. Cause unknown; needed a live repro and a core dump.

- [x] Root cause of the 137 hang found and recorded in this ticket (CounterStrikeSharp's exit path or the engine's), and whether the 139 is the same
- [x] If it is ours: quit exits cleanly at the no-CSS rate, and coexistence.sh drops its 137 note; otherwise the note's `shortcut:` names the engine cause

## Comments

- 2026-12-04 (agent): Diagnosed. See PR #83 (head a92d5011) and `tmp/d20-report.md`.
  - 137 (hang): I got a core of a hung server (css-m5). It was dumped with SIGSYS: the engine catches ABRT and SEGV, and SIGSYS is neither caught nor ignored.
    - The main thread is inside `exit()`, in `_dl_fini`, running a libtier0 static destructor. It spins at 100% CPU walking a linked list that loops back on itself (tier0+0x2fb1d0).
    - That function's error path logs mimalloc's `corrupted meta-data in thread-free list`, so this is the engine's mimalloc heap being torn down.
    - CSS's .NET runtime allocates on that heap. In the core, libcoreclr's `_Znwm@GLIBCXX_3.4` GOT entry points at `libengine2.so`'s `operator new`, which calls tier0's `g_pMemAlloc`. libclrjit imports the same symbols, so it very likely binds the same way (I checked only coreclr's GOT).
    - The .NET threads are still alive at exit: Finalizer, Tiered Compilation, ThreadPool, Timer and others.
    - It is not CSS's own exit code: by then the own-KHook workers have been joined and the core has stopped.
    - So it is the engine's heap teardown racing a runtime that CSS hosts. The code that hangs is the engine's; the mitigation is ours.
  - 139 (segfault): not the same failure. Since 11-27 every 139 at quit came after `meta force_unload` or an unload and reload, which is D18's unsupported path. Plain quits: 0 of about 600. I have no core of a quit 139, so its mechanism is unconfirmed.
  - Rates: history with CSS about 12% in Plugin Mode, about 22% in Proxy Mode; without CSS 0 of about 63. My controlled runs: 1 of about 66 with CSS (smoke 1/10, all other shapes 0/56), 0 of 4 without. Too rare locally to compare before and after at 10 runs per arm.
  - Mitigation (now ticket 23, M · med): after its clean stop, CSS ends the process without the tier0 teardown: register an `on_exit` handler before the .NET host starts, keep the library loaded with RTLD_NODELETE, and in the handler run `fflush(NULL)` then `_exit(status)`. Not implemented here: it skips every later destructor in the process (the engine's, Metamod's, possibly .NET's ProcessExit log flush), changes exit behaviour for every server operator, and showing an effect needs about 50 or more heavy-suite runs per arm.
  - Quit judging is unchanged. The notes in coexistence.sh, meta-unload.sh and write-path.sh now name the cause.
- 2026-12-04 (agent, main session): PR #83 merged into `hardening/spec-d` as c68fb5b7. The mitigation is ticket 23 (later). The release checklist's 137 note names the cause.
- 2026-12-04 (main): Reframed by the quit A/B (Plugin Mode, Metamod 1494, CS2 1.42.0.1, production-like load: CSharspy + QuitLoad + 10 bots).
  - Cause, as above: at exit, `_dl_fini` runs tier0's static destructor, which spins on mimalloc's thread-free list. That list is corrupted because .NET threads allocate on the engine heap.
  - Upstream v1.0.381 masks it: it segfaults (139) earlier in exit, in a static ConCommand destructor (12/12 quits; ticket 24). hardening.2 gets past that point and hangs on 82% of quits (9/11, Fisher p = 6.7e-5). The fork did not add the defect; it removed the crash that hid it.
  - The local rates above (about 1.5%, history about 12%) were without that load. Mitigated by ticket 23 (in hardening.3); the ConCommand path by ticket 25; the force_unload 139 is ticket 26.

