# 18: Detect new CS2 builds and archive them so the per-build job runs

Spec: `.scratch/hardening-c-fast-fix/spec.md` (CI per build). Found 2026-12-04, from ticket 11's job never having run on a real new build.

**What to build:** Valve shipped a new CS2 build that nothing noticed: SourceRevision 11288028 (VersionDate Nov 30 2026, PatchVersion still 1.42.0.1, Steam buildid 27045800). It is not archived in `~/dev/cs2-builds` (it would be `1.42.0.1b`), the Gamedata Feed has a snapshot for 11268945 only, and the e2e and CI servers are still on 11268945. Two gaps:

- No automatic build archiver exists. The PoC repo owns it: `~/dev/cs2-0downtime-mod-stack-poc/.scratch/build-archive/issues/01-local-build-archiver.md` (workstream M, ready-for-agent).
- The per-build job (ticket 11, data repo `tools/per_build.py`) only processes builds with an `archived.json` marker, and no archived build has one, so the job has never had input.

This ticket gets a new build from Steam to a per-build run: the archiver (PoC M01) polls Steam, archives the build into `~/dev/cs2-builds/<build-id>/` and writes `archived.json` last in the format `per_build.py` reads (README, New-build event); the timer runs on the laptop. Updating the CI server also needs a Steam login (markus-wa/cssharp-gamedata#10: anonymous steamcmd gets `Access Denied` on depot 2347770).

**Blocked by:** external: PoC build archiver (M01); markus-wa/cssharp-gamedata#10 (Steam account, Markus)

**Status:** needs-triage

**Tier:** later (found during the work)

**Size / risk:** M · med. Cross-repo (PoC archiver, data repo job); needs a Steam login (human step) and live validation on a real Valve update; builds missed while the laptop sleeps are lost unless back-filled.

- [ ] A new CS2 build is archived (Linux and Windows binaries, `steam.inf`, manifest ids) without a human step, with `archived.json` written last
- [ ] The per-build job picks it up and opens its data-repo PR
- [ ] 11288028 archived (as `1.42.0.1b`) and run through the job, so the feed gets its snapshot (spec Later note)
- [ ] Existing archived builds get `archived.json` markers, or the job is told to skip them on purpose
