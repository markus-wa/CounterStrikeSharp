# 14: CI jobs for Proxy Mode

Spec: `.scratch/hardening-d-own-loader/spec.md` (Testing Decisions). Extends spec C's I7 per-build CI.

**What to build:** Add two jobs to the per-build CI: "Proxy Mode, no Metamod: boot + native test suite" and "Proxy Mode under Metamod + CS2Fixes + MultiAddonManager: boot, map change, `MetaFactory`, shutdown". Both run on every new CS2 build next to the Plugin Mode job. Until this exists, 11's checklist runs by hand per release.

**Blocked by:** 06, spec C I7 (per-build CI, not yet specced) (stale, resolved: spec C I7 is spec C ticket 11, resolved 2026-11-27; nothing blocks 14)

**Status:** resolved (PR #79, merged into `hardening/spec-d` as 0bb98760; data repo PR markus-wa/cssharp-gamedata#2, merged as 4a17436). First real run on build 11288028 (markus-wa/cssharp-gamedata#12, archived by hand): proxy boot ok, `proxy-metamod` pass, `third-party` inconclusive (see 11).

**Tier:** 3 dependent add-on · later

**Size / risk:** M · med. Third-party plugin builds in CI may lag game updates; their failure must not fail CounterStrikeSharp's job.

- [x] Both jobs run on a new build and report pass/fail separately from the Plugin Mode job (11288028, markus-wa/cssharp-gamedata#12)
- [x] A broken third-party plugin marks the coexistence job "inconclusive", not "failed" (unit-tested with fakes; the live third-party run is for a human, see comment)

## Comments

- 2026-12-04 (agent): Built in CI per build, which is the data repo's `tools/per_build.py` on the laptop (spec C ticket 11), not GitHub Actions. GitHub runners can't boot CS2: the install is 67 GB, a hosted runner has about 14 GB free, and the fork has 0 self-hosted runners.
  - Data repo PR markus-wa/cssharp-gamedata#2 (`spec-d/14-ci-proxy-mode-jobs`, d2b24c3). When main has Proxy Mode, three steps run next to the release and main boots:
    - boot `proxy`: `run.sh --gameinfo proxy`, booting with the native xUnit suite. It writes its own boot record, `reports/<rev>/proxy.linux.txt`.
    - job `proxy-metamod`: `coexistence.sh` first-party rows. Proxy Mode under Metamod with the fixture: boot, map change, MetaFactory, unload, shutdown. Pass or fail.
    - job `third-party`: `coexistence.sh` with the pinned CS2Fixes v2.2.1 and MultiAddonManager v1.7.5. Pass, fail, inconclusive or not run. Inconclusive means the plugins fail in Plugin Mode too, or can't be fetched.
    - Each job gets its own row in the per-build PR. A failure in Proxy Mode or a failed job labels the PR `code regression`. Inconclusive never blocks `no change`.
    - `third-party` runs only with `CSS_CI_THIRD_PARTY=1`, which the systemd unit sets. The dry-run tests never set it.
  - Fork PR #79 (head c10a564c, merges spec-d 429edfbf):
    - `eng/e2e/mm-addons.txt` holds the pins (sha256). `eng/e2e/fetch-mm-addons.sh` downloads, verifies and extracts them, and prints `CSS_E2E_MM_ADDONS`.
    - coexistence's first-party `proxy` row now checks that MetaFactory finds IPluginManager.
    - New Build & Publish job `mm_addons` fetches and verifies the pins on every PR.
  - Verified:
    - data unit tests: 11 new, 28 total, green in data PR CI.
    - live laptop dry run 1.41.9.7 -> 1.42.0.1 on b2d1177d: release, main and proxy each 257/0/4. `proxy-metamod` pass, 4/4 rows; `proxy unload` got a 137 note (D20). `third-party` not run.
    - fetch script tested locally: fresh download, cached rerun, sha mismatch exits 1.
  - Not run: the third-party rows. Agents must not run those binaries. A human runs it: after the runbook setup (the laptop job has never run: no ~/.cache/cssharp-ci, timer not installed), `systemctl --user start cssharp-ci-per-build.service`, or checklist step 5 with `CSS_E2E_MM_ADDONS=$(eng/e2e/fetch-mm-addons.sh DIR)`.
  - Pre-existing: DryRunTest 1.41.9.7 -> 1.42.0.1 fails its final byte-equality check against `snapshots/11268945/linux.json`. Data PR markus-wa/cssharp-gamedata#1 added CGameEntitySystem listener signatures to that seed after the fixture was made, so the fixture needs regenerating. This is not caused by ticket 14.
  - Release checklist (hardening/plan) follow-up: step 5 can name the pins and the fetch script. Spec C I7 is resolved, so the "Blocked by" line is stale.
- 2026-12-04 (agent, review): one review+fix round, full review in `tmp/d14-review.md` (a local file at the time, not kept).
  - Fixed, data 302c706: `e2e_env` passed the caller's `CSS_E2E_MM_ADDONS` to `coexistence.sh`, so `proxy-metamod` and the dry-run tests ran third-party plugins without `CSS_CI_THIRD_PARTY=1` from a shell that had it exported; now dropped, test added.
  - Fixed, data 302c706: `tools/fixtures/11228971.linux.json` regenerated the README way; the round trip gives the seed byte for byte again (pre-existing DryRunTest failure).
  - Fixed, fork 6c6c3a4c: the Plugin Mode reference row now runs `meta unload cs2fixes` like the Proxy row, so a CS2Fixes broken on unload is inconclusive, not a Proxy Mode regression. `shortcut:` left: the reference row doesn't check MultiAddonManager003.
  - Fork 6c6c3a4c: dropped Build & Publish job `mm_addons` (result independent of the PR, third-party download on every PR and tag; per-build reports a failed fetch as inconclusive).
  - Static safety audit: third-party binaries run only from the laptop unit behind `CSS_CI_THIRD_PARTY=1`; no CI workflow, manual run or test runs them.
  - "Blocked by spec C I7" is stale (resolved), annotated above.
  - Not run: live DryRunTest boot, third-party rows (a human runs them on the first runbook run; that also validates the reference-row change).
- 2026-12-04 (agent, main session): Merged: fork #79 into `hardening/spec-d` as 0bb98760, data markus-wa/cssharp-gamedata#2 by Markus as 4a17436. Release checklist step 5 now names the pins (`eng/e2e/mm-addons.txt`) and `eng/e2e/fetch-mm-addons.sh`. Markus ran the third-party rows by hand at the D11 head: inconclusive, the Plugin Mode reference row crashes too (ticket 11). Open (Markus): the runbook setup and the first run of the laptop unit (`cssharp-ci-per-build`), which runs the third-party row with `CSS_CI_THIRD_PARTY=1` for the first time and validates the reference-row change.
- 2026-12-04 (main): The "first run pending" note is replaced: CS2 build 11288028 shipped Nov 30 and the job never saw it. The archiver gap is spec C 18, the steamcmd login is markus-wa/cssharp-gamedata#10.
- 2026-12-04 (main): The job has now run once on a real build: 11288028, markus-wa/cssharp-gamedata#12 (spec C 18). Release, `main` and proxy boots ok, proxy-metamod pass, third-party inconclusive (see ticket 11). Archiving was by hand; the steamcmd login is fixed (markus-wa/cssharp-gamedata#10 closed).
