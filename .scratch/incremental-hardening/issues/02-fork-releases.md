# 02: Fork releases (workstream F) and the PGL consumer bump

Split out of `01-bundle-cut-followups.md` candidate 1 (F) on 2026-12-04, once the first release was cut. Tracks each fork pre-release tag, what it carries, its known limits and the PGL runtime pin that consumes it.

**Status:** in-progress (hardening.2 released as a pre-release 2026-12-04; hardening.3 scope below; the consumer bump waits for Markus: hardening.2 or .3)

## Releases

| Tag | Carries | Branch / PR | Status |
| --- | --- | --- | --- |
| `v1.0.381-hardening.1` | specs A + B + FailMode (A16) on upstream v1.0.381 | `hardening/release-ab` (2112f355), PR markus-wa/CounterStrikeSharp#40 (into fork `main`; merging is a separate decision) | released 2026-12-03 as a pre-release; v1.0.342 stays "Latest". Zip names say `1.0.381-hardening-release-ab.1` (GitVersion takes the branch name, not the tag) |
| `v1.0.381-hardening.2` | release-ab + `hardening/spec-e` + `hardening/spec-d` (both carry spec C), so specs A–E on upstream v1.0.381 | `hardening/release-abcde` (f60e5655), draft PR markus-wa/CounterStrikeSharp#86 (never merge) | released 2026-12-04 06:21:50Z as a pre-release, https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.2 (tag object 76a41573 → f60e5655); v1.0.342 stays "Latest". Pre-created with `gh release create --prerelease --latest=false` right after the tag push, so it was never "Latest" (hardening.1 was flipped afterwards); the workflow then appended the changelog and the 4 zips (`1.0.381-hardening-release-abcde.1`). Release CI green; e2e on 1.42.0.1: 29 of 32 pass, 3 test-side failures, no product failure (below) |

Known limits of hardening.2 (all in the release notes):
- Quit hang (spec D 20): not mitigated; D23 (fast exit at quit) is not in hardening.2. Supervisors need a kill timeout.
- C17: the Gamedata Feed over a silently-dropping IPv6 route times out without an IPv4 fallback, then boots on cached or bundled Gamedata.
- D11: third-party coexistence is inconclusive (CS2Fixes v2.2.1 + MultiAddonManager v1.7.5 crash at boot in Plugin Mode too). First-party coexistence passes.
- Proxy Mode and runtime tier0 are Linux-only; Windows is built, not run live.

## hardening.2 verification (2026-12-04, f60e5655)

| Check | Result |
| --- | --- |
| Merge | spec-e first: 1 conflict (`build-and-publish.yml`: the fork's publish job and the spec stack's gamedata job, guards and pins). spec-d second: CMake split + E's tier0/entity sources on `counterstrikesharp_core`; `mm_plugin.cpp` from D; E's tier0 check, self-tests and lifecycle gate ported into D's `core.cpp`; `CreateInterface` dropped from `sdk_static_libs.cpp`; link guard pointed at the core |
| Native (sniper) | doctest 283 pass / 33 skip; ctest 1/1; khook-instance 3/3; tier0 link guard, entity-reads guard, Proxy imports, core exports clean |
| Managed | 363 pass |
| CI on PR #86 | all green; gamedata seq floor 1 |
| Feed-defaults boot (built tree) | exact build 1.42.0.1 / 11268945 from the feed, seq 1, key 46e04bbbeb56f109 |
| Published Linux zip booted (core, Bootstrap, Proxy, gamedata.json), feed defaults | smoke 281/0, same feed line (exact build 11268945, key 46e04bbbeb56f109) |
| e2e 1.42.0.1 (finished 06:57:31Z) | 29/32 pass. Fails, all test-side: `contract` (jq filter vs the `sourceRevision` stamp), `entity-lifecycle` (E14 test expects `OnEntityCreated` with lifecycle events off), `restart-notice` (the data repo publisher since 49c2205 refuses the test key). Each one's product behaviour passes with a test-side workaround. Results: PR #86 comment 7404096959 |
| 11288028 boot | skipped (CI server stayed on 11268945, steamcmd failed). Covered since by the per-build run (spec C 18, feed seq 2) |

Timing: tag at 06:21:50Z (after CI green, without waiting for e2e, per Markus); e2e finished at 06:57:31Z. No real failure, so the tag and assets are unchanged.

Lanes (load about 13; no boot-timeout reruns were needed):

| Lane | Cases | Result |
| --- | --- | --- |
| sequential, before the split | smoke-build, feed-defaults, check-transmit, client-print, coexistence, commit-suicide, contract, entity-io, entity-lifecycle | 7 pass, contract and entity-lifecycle fail |
| 1 (default home) | fail-mode, game-class-virtuals, game-events, game-frame, icvar, isource2server, kill-switch, never-moved, required-engine-features, say-hooks, server-game-clients, take-damage, + contract with fixed filter | all pass |
| 2 (own home, reflink-seeded, removed after: no hardlinks) | proxy-mode, layouts, fatal, gamedata-feed, game-system-events, ivengineserver2, level-lifecycle, meta-unload, restart-notice, tier0, write-path, + restart-notice with trusting publisher, + published-asset boot | restart-notice fails before boot; the rest pass |

## hardening.3 scope

Fixes in progress (an agent is on them). Test-side fixes from hardening.2's e2e, plus the CI friction follow-up (spec C 19):
1. `eng/e2e/cases/contract.sh`: case 2's `with_entries(.value |= del(.vtable))` errors on the string `sourceRevision` entry (spec C). Apply it only to object values.
2. `entity-lifecycle`: `LayoutTests.HandlersWithEntityArguments_SkipOnlyWhileEntityLookupIsDisabled` asserts `created >= 2` whenever EntityLookup is available, but the case kills `cssharp.entity/lifecycle-events`. Gate the assertion on `EntityLifecycleEvents`, or allow it in the case.
3. `eng/e2e/cases/restart-notice.sh`: since cssharp-gamedata 49c2205, `publish.py --previous` only trusts the production and backup keys, so the test-key seq 2 publish is refused. Needs a test-key trust option in the publisher (cross-repo) or a different seq 2 setup.
4. Spec C 19: a feed publish breaks fork CI until the bundle stamp is bumped (needs-triage; the stamp bump itself is already on release-abcde).

Branch state: fork #88 (bundle the 11288028 stamp) is merged into spec-c d00478e1, then forward into spec-d 543266b4, spec-e b60829b0 and release-abcde 11fbcc28 (which also has `eng/e2e/suite.sh`).

## Consumer: PGL runtime pin

- PGL-ESPORTS/esportal-monorepo#1463 (the runtime repo/version settings, no-op until set): merged.
- PGL-ESPORTS/esportal-monorepo#1462 (pins the fork release, `cs2/css-hardening-preview`): draft, on hold until hardening.2 or .3 (Markus, 2026-12-04). Staging smoke on bundle `crispy2.pr1462.2026-12-04.bd359d21` (hardening.1) passed: game servers boot, bots play. When the next tag exists, move the pin and rerun the staging bundle. Open decision (Markus, 2026-12-04): move #1462 to hardening.2 now (the release agent recommended it, since the failures are test-only) or wait for .3; #1462 stays a draft until then. Before any prod merge, treat the fork tag as immutable (never re-tag) or add a sha256 pin.
- In-game integration scenarios on hardening.1: 13 of 14 pass; `pgl_tac_freeze_edge` is flaky (fork 3 of 7, stock 2 of 2, machine load about 20 throughout; no code reason found).

## Process (Markus, 2026-12-04)

- Deterministic e2e runs use `eng/e2e/suite.sh` (fork #87, merged into spec-c acd50526, forward to spec-d 893bfb1f and spec-e e0ace3e8): one build, `--lanes N`, each failure rerun once alone, `summary.md`. Not agents.
- The tracker is written once per milestone, not per ticket (this batch is the hardening.2 milestone).
- A cheaper model for mechanical agents: markus-wa/claude-config#57.
- After a milestone tag: move the per-build checkouts (task below) and merge spec-c, spec-d and spec-e forward into release-abcde for the next release (suite.sh runs the e2e).

## Tasks

- [x] hardening.1 cut and published (pre-release)
- [x] hardening.2 cut and published (pre-release); known limits in the release notes (2026-12-04)
- [ ] hardening.3: the three test fixes + spec C 19 (in progress, an agent is on the fixes)
- [ ] Per-build checkouts moved: `~/.cache/cssharp-ci/fork` to `v1.0.381-hardening.2`, `~/.cache/cssharp-ci/main` to `hardening/release-abcde` (the first branch with D and E), each with a submodule update and a generator rebuild as in the cssharp-gamedata README (in progress, today)
- [ ] Quiet-machine timing reruns: `pgl_tac_freeze_edge` about 10 runs each on fork and stock, and spec D 01's boot-time re-measure in the same window (in progress, agent waiting for a quiet machine; hardening.2's e2e ran at load about 13; results come in a later batch)
- [ ] #1462 moved to hardening.2 or .3 (Markus deciding), staging bundle rerun, then Markus decides stage-only vs merge
- [ ] D11 checklist step 5 (third-party rerun on the hardening.2 candidate): Markus only. The per-build run for 11288028 already ran the third-party job on hardening.1: inconclusive (CS2Fixes / MultiAddonManager exit 139 in Plugin Mode too)

## Comments

- 2026-12-04 (main): Created from the tracker audit (batch 8). hardening.1 facts from the release session; hardening.2 and the timing reruns are running and get their results here.
- 2026-12-04 (main): Batch 9, hardening.2 milestone. Released (https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.2, tip f60e5655, pre-release, 4 zips). The published Linux zip booted with feed defaults: exact build 11268945 from the feed, key 46e04bbbeb56f109, smoke 281/0. e2e 29 of 32; the 3 failures are test-side, fixes go to hardening.3 with spec C 19. Open for Markus: the D11 step 5 rerun, and #1462 on hardening.2 or .3. C18 progress is in spec C 18.
