# 18: Detect new CS2 builds and archive them so the per-build job runs

Spec: `.scratch/hardening-c-fast-fix/spec.md` (CI per build). Found 2026-12-04, from ticket 11's job never having run on a real new build.

**What to build:** Valve shipped a new CS2 build that nothing noticed: SourceRevision 11288028 (VersionDate Nov 30 2026, PatchVersion still 1.42.0.1, Steam buildid 27045800). It is not archived in `~/dev/cs2-builds` (it would be `1.42.0.1b`), the Gamedata Feed has a snapshot for 11268945 only, and the e2e and CI servers are still on 11268945. Two gaps:

- No automatic build archiver exists. The PoC repo owns it: `~/dev/cs2-0downtime-mod-stack-poc/.scratch/build-archive/issues/01-local-build-archiver.md` (workstream M, ready-for-agent).
- The per-build job (ticket 11, data repo `tools/per_build.py`) only processes builds with an `archived.json` marker, and no archived build has one, so the job has never had input.

This ticket gets a new build from Steam to a per-build run: the archiver (PoC M01) polls Steam, archives the build into `~/dev/cs2-builds/<build-id>/` and writes `archived.json` last in the format `per_build.py` reads (README, New-build event); the timer runs on the laptop. Updating the CI server also needs a Steam login (markus-wa/cssharp-gamedata#10: anonymous steamcmd gets `Access Denied` on depot 2347770).

**Blocked by:** external: PoC build archiver (M01). The Steam login is done (markus-wa/cssharp-gamedata#10 closed, see the 2026-12-04 comment).

**Status:** in-progress (11288028 archived by hand and run through the job, feed seq 2 live; automatic detection and archiving still open)

**Tier:** later (found during the work)

**Size / risk:** M · med. Cross-repo (PoC archiver, data repo job); needs a Steam login (human step) and live validation on a real Valve update; builds missed while the laptop sleeps are lost unless back-filled.

- [ ] A new CS2 build is archived (Linux and Windows binaries, `steam.inf`, manifest ids) without a human step, with `archived.json` written last (contract: data repo README, New-build event; PoC M01 does not cite it yet, moved here from ticket 11)
- [x] The per-build job picks it up and opens its data-repo PR (once, for 11288028: markus-wa/cssharp-gamedata#12; the archive step was by hand)
- [x] 11288028 archived (as `1.42.0.1b`) and run through the job, so the feed gets its snapshot (spec Later note): feed seq 2
- [ ] Existing archived builds get `archived.json` markers, or the job is told to skip them on purpose

## Comments

- 2026-12-04 (main): Progress; 11288028 is through the job, automatic detection and archiving is still open.
  - Root cause of the steamcmd 0x6 (`App '730' state is 0x6`): an anonymous login gets `Access Denied` on depot 2347770. Fixed by markus-wa/cs2-0downtime-mod-stack-poc#1 (merged 58f6b278 into `resolver-poc`): the harness logs in with a keyring account (`secret-tool lookup service cssharp-ci-steam-user` / `cssharp-ci-steam-pass`, Steam Guard off). Credentials go on steamcmd's stdin and are redacted from all output; failures read "steam login failed" / "steam auth denied". Anonymous login was dropped.
  - markus-wa/cssharp-gamedata#11 (merged 42c16f53): the job's `per_build` records "steam auth denied" instead of "boot failure". markus-wa/cssharp-gamedata#10 closed.
  - Build 11288028 (Nov 30, PatchVersion 1.42.0.1, buildid 27045800): the CI server was updated, then archived by hand as `~/dev/cs2-builds/1.42.0.1b` (Markus wrote `archived.json`). All 4 binaries are byte-identical to 1.42.0.1; only `steam.inf` and content depot 2347770 changed.
  - Per-build run 2026-12-04 14:15-14:28: markus-wa/cssharp-gamedata#12 (merged 6867698c), published as feed seq 2 (run 47282448608; verified live: 11288028 listed, signed by key 46e04bbbeb56f109). Snapshots are byte-identical to 11268945's. The release (hardening.1), `main` and proxy boots all ok; proxy-metamod pass; third-party inconclusive (CS2Fixes / MultiAddonManager exit 139 in Plugin Mode too, as in spec D 11). The stale run 47279533202 from the markus-wa/cssharp-gamedata#11 merge was cancelled by Markus.
  - Still open: automatic detection and archiving (PoC `build-archive/issues/01`). This time the archiving was done by hand.
  - The first feed publish after this exposed ticket 19: the fork's CI broke until the bundle stamp was bumped.
- 2026-12-04 (main): Batch 12, status check. No new build since 11288028: Steam UpToDateCheck says 1.42.0.1 is current (22:05 +08; this check misses SourceRevision-only builds like 11288028). `cssharp-ci-per-build.timer` fires every 15 min and finds nothing new. PoC M01 is still ready-for-agent, so detection is still manual. Only `1.42.0.1b` has `archived.json`.
