# 11: CI per build tracer

Spec: `.scratch/hardening-c-fast-fix/spec.md` (CI per build). ADR-0001.

**What to build:** When the build archiver (PoC repo) archives a new CS2 build, it emits a new-build event, and a CI job on the laptop picks it up. The job:

1. Boots a headless Linux dedicated server on the new build with the latest fork release and the feed's current Gamedata.
2. Collects the Resolution Report and runs the native xUnit suite.
3. Opens a PR on the data repo that adds a snapshot entry for the new `SourceRevision` (the carried-forward Gamedata) with the report diff against the previous build and the test results in the body. The PR is opened even when nothing changed, labelled "no change".

A human merges. Nothing is auto-merged. The PR is the notification.

**Blocked by:** 08; external: the PoC archiver's new-build event (agree on the event shape with that repo's ticket)

**Status:** resolved

**Tier:** 3 · must

- [ ] The event contract (marker file or hook script: build id, paths) is documented in both repos (data repo README "New-build event" only; the PoC side is not placed: PoC `build-archive/issues/01` does not mention `archived.json`. Moved to ticket 18)
- [x] Dry run on the archived pair 1.41.9.7 → 1.42.0.1 produces the expected PR payload (report diff shows the ISource2Server Heals), skipped when the archive is absent
- [x] A no-change build produces a "no change" PR
- [x] A boot failure or test failure is reported in the PR body, not swallowed
- [x] Runbook: how to start, stop and re-run the job on the laptop; Markus named as owner

## Comments

- 2026-11-27: Resolved. Data repo `tools/per_build.py` (carry_forward → ensure_server → boot_release → propose), systemd user timer, README runbook (owner: Markus). New-build event = `~/dev/cs2-builds/<id>/archived.json` written last; text for the PoC archiver ticket in `~/dev/other/cssharp-hardening-research/spec-c-notes/poc-archiver-event-text.md` (not placed: PoC repo has uncommitted edits). Fork: `run.sh` refreshes the server copy on build change and no longer leaks `build.lock`. Dry run 1.41.9.7 → 1.42.0.1 shows the 10 ISource2Server Heals. Not verified live: steamcmd update, real `gh pr create`, systemd units.
- 2026-12-04 (main): The job has never run on a real new build. No archived build carries an `archived.json` marker (no archiver writes one yet), so a new CS2 build, SourceRevision 11288028 (VersionDate Nov 30 2026, PatchVersion 1.42.0.1, Steam buildid 27045800), went unnoticed: ticket 18. Its server update also fails: anonymous steamcmd gets `Access Denied` on depot 2347770 (`App '730' state is 0x6`), so the job needs a Steam login: markus-wa/cssharp-gamedata#10 (blocked on Markus: Steam account). Ticket 11 stays resolved (the dry run and runbook ACs hold); the live path is tracked there.
- 2026-12-04 (main): The job's first real run: build 11288028, markus-wa/cssharp-gamedata#12 (details in ticket 18). The Steam login is fixed (markus-wa/cssharp-gamedata#10 closed).
