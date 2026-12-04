# 20: Server sometimes hangs or segfaults at quit (exit 137 / 139)

Spec: `.scratch/hardening-d-own-loader/spec.md` (Testing Decisions → live matrix). Found in 18 and 11 and their reviews.

**Problem:** At `quit`, the server often doesn't exit cleanly. About 7% of e2e runs exit 137 (hung, killed by run.sh; 45 of ~680 in the local runs history) and about 40% exit 139 (segfault), both after `CNetworkSystem::Shutdown()`. Because of that, the e2e cases judge quit by the line `^CNetworkSystem::Shutdown()$` (meta-unload.sh) or by the last line `...vpost!` (coexistence.sh), not by the exit code. coexistence.sh records such a 137 as a `note:` (`shortcut:` in the script), and the release checklist (`.scratch/hardening-d-own-loader/release-checklist.md`) treats it as a note.

The hang looks tied to CounterStrikeSharp being loaded (11's review):
- coexistence rows hang in 10 of 20 runs, against about 10% of other harness runs and 0 of 47 runs without CounterStrikeSharp loaded;
- a Plugin Mode repro (fixture `meta unload` + changelevel) hung 1 of 4 times with CounterStrikeSharp and 0 of 4 without; a plain smoke run on e5a945e5 hung too.

So the coexistence 137 note can hide a hang in CounterStrikeSharp's own exit path (static destructors, own-KHook worker joins, .NET). It can't hide one in core stop, Metamod plugin unload or `KHook::Shutdown`, which all print before the last line.

**Next step:** core-dump a hung server. The repro script `/home/markus/.claude/jobs/3238fb9f/tmp/d11r/repro.sh` found no process: fix its PID match first, then run with `CSS_E2E_CORE=1`, send SIGABRT to the hung PID and read the dump with `coredumpctl gdb`. (18 found that the engine's signal handlers can swallow SIGABRT; if no dump appears, that is the first thing to check.)

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** M · med. Cause unknown; needs a live repro and a core dump.

- [ ] Root cause of the 137 hang found and recorded in this ticket (CounterStrikeSharp's exit path or the engine's), and whether the 139 is the same
- [ ] If it is ours: quit exits cleanly at the no-CSS rate, and coexistence.sh drops its 137 note; otherwise the note's `shortcut:` names the engine cause
