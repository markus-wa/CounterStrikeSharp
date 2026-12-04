# 02: Fork releases (workstream F) and the PGL consumer bump

Split out of `01-bundle-cut-followups.md` candidate 1 (F) on 2026-12-04, once the first release was cut. Tracks each fork pre-release tag, what it carries, its known limits and the PGL runtime pin that consumes it.

**Status:** in-progress (hardening.4 released as a pre-release 2026-12-04; PGL-ESPORTS/esportal-monorepo#1462 pinned to it and ready to merge; merge, `cs2-plugin/rel-*` tag and bundle selection are Markus's)

## Releases

| Tag | Carries | Branch / PR | Status |
| --- | --- | --- | --- |
| `v1.0.381-hardening.1` | specs A + B + FailMode (A16) on upstream v1.0.381 | `hardening/release-ab` (2112f355), PR markus-wa/CounterStrikeSharp#40 (into fork `main`; merging is a separate decision) | released 2026-12-03 as a pre-release; v1.0.342 stays "Latest". Zip names say `1.0.381-hardening-release-ab.1` (GitVersion takes the branch name, not the tag) |
| `v1.0.381-hardening.2` | release-ab + `hardening/spec-e` + `hardening/spec-d` (both carry spec C), so specs A–E on upstream v1.0.381 | `hardening/release-abcde` (f60e5655), draft PR markus-wa/CounterStrikeSharp#86 (never merge) | released 2026-12-04 06:21:50Z as a pre-release, https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.2 (tag object 76a41573 → f60e5655); v1.0.342 stays "Latest". Pre-created with `gh release create --prerelease --latest=false` right after the tag push, so it was never "Latest" (hardening.1 was flipped afterwards); the workflow then appended the changelog and the 4 zips (`1.0.381-hardening-release-abcde.1`). Release CI green; e2e on 1.42.0.1: 29 of 32 pass, 3 test-side failures, no product failure (below) |
| `v1.0.381-hardening.3` | hardening.2 + spec D 23 fast exit at quit (#91) + spec D 25 static ConCommands (#94) + the 11288028 bundle stamp (#88) + e2e and tooling fixes (#87, #89, #90, #93, #95), so specs A–E on upstream v1.0.381 | `hardening/release-abcde` (8b486430), draft PR markus-wa/CounterStrikeSharp#86 (never merge) | released 2026-12-04 09:40:08Z as a pre-release, https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.3 (tag object d0c92261 → 8b486430); v1.0.342 stays "Latest". Created with `gh release create --prerelease --latest=false` right after the tag push, so it was never "Latest". CI green (run 47306788426); full e2e on 1.42.0.1, 8 lanes: 30 of 30 pass on the first run (below). The tag's Build & Publish run (47308665957) appended the changelog and the 4 zips (`…1.0.381-hardening-release-abcde.1.zip`, the same names as hardening.2) |
| `v1.0.381-hardening.4` | hardening.3 + spec D 26 quit after force_unload (#96) + spec D 27 quit after a failed .NET start (#97), so specs A–E on upstream v1.0.381 | `hardening/release-abcde` (8984c427), draft PR markus-wa/CounterStrikeSharp#86 (never merge) | released 2026-12-04 10:36:40Z as a pre-release, https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.4 (tag object 3e4828f2 → 8984c427); v1.0.342 stays "Latest". Tagged optimistically right after the merge, without waiting for the suite (Markus, new process). Tag build run 47317548498 passed: 4 zips `…1.0.381-hardening-release-abcde.1.zip` (the same names as hardening.3). Full e2e on the tag afterwards, 8 lanes: 30 of 30 pass on the first run (below) |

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

## hardening.3 (2026-12-04, 8b486430)

What's new over hardening.2 (release notes):
- Spec D 23 fast exit at quit (#91, Linux): once CounterStrikeSharp has stopped with the server, the process ends after the remaining exit handlers (stdio flushed, exit status kept), without the library destructors and tier0's heap teardown.
- Spec D 25 (#94): the core's `css_dump_schema` and `css_dump_leaks` are never destroyed, so an exit without the fast exit neither crashes in the engine's cvar teardown nor reads freed memory.
- Bundled Gamedata stamped for CS2 build 11288028 (content unchanged: binaries byte-identical to 11268945).
- Test and tooling only: `eng/e2e/suite.sh`, run.sh, and the contract, restart-notice, kill-switch, gamedata-feed and LayoutTests fixes (below).

Known limits of hardening.3 (all in the release notes; the two 139s and the Gamedata Feed line were added by an edit after publish):
- The fast exit only applies once CounterStrikeSharp has stopped. After `meta force_unload`, or a start that fails after .NET started, exit runs in full as before and may hang; supervisors still need a kill timeout. Linux only.
- Quit after `meta force_unload` crashes (139) in the core's static teardown (spec D 26, fixed in hardening.4).
- Quit after a failed .NET start crashes (139) in a double release of the console-command callbacks, also in hardening.2 (spec D 27, fixed in hardening.4).
- The Gamedata Feed is on by default (since hardening.2): outbound HTTP to `cssharp-gamedata.saiko.tech` at boot and every 15 min, and a snapshot can carry Kill Switches. `"GamedataFeedEnabled": false` in `core.json` turns it off.
- C17: the Gamedata Feed over a silently-dropping IPv6 route times out without an IPv4 fallback, then boots on cached or bundled Gamedata.
- D11: third-party coexistence is inconclusive (CS2Fixes v2.2.1 + MultiAddonManager v1.7.5 crash at boot in Plugin Mode too). First-party coexistence passes in every mode.
- Proxy Mode, runtime tier0 and the fast exit are Linux-only; Windows is built, not run live.

Quit hang, reframed (spec D 20, 23, 24):
- Cause: at exit, `_dl_fini` runs tier0's static destructor, which spins on mimalloc's thread-free list. That list is corrupted because .NET threads allocate on the engine heap.
- Upstream v1.0.381 masks it: it segfaults (139) earlier in exit, in a static ConCommand destructor (spec D 24; fixed for the fork by D25).
- Quit A/B under production-like load (CSharspy + QuitLoad + 10 bots, Plugin Mode, Metamod 1494): upstream 12/12 exit 139, hardening.2 hangs on 82% of quits (9/11, Fisher p = 6.7e-5). So D23 was required before the PGL pin (PGL-ESPORTS/esportal-monorepo#1462 held for hardening.3, Markus).
- D23 measured on 8 lanes under heavy load (spec D 23 has the details):

| Mode | Before (hangs) | After (hangs) | p | Exit time |
| --- | --- | --- | --- | --- |
| Plugin | 22/24 | 0/23 | 1.9e-11 | ~15 s → ~1 s |
| Proxy | 21/24 | 0/23 | 1.6e-10 | ~15 s → ~1 s |

Test fixes (the 3 hardening.2 e2e failures, then the stamp drift; all merged and forwarded):

| # | Fix | PR | Merged |
| --- | --- | --- | --- |
| 1 | `contract.sh` case 2: `map_values(if type == "object" then del(.vtable) else . end)`, so spec C's `sourceRevision` string survives | #89 | spec-c c57ec91d |
| 2 | `LayoutTests.HandlersWithEntityArguments_SkipOnlyWhileEntityLookupIsDisabled`: `created >= 2` only while `EntityLifecycleEvents` is available | #90 | spec-e 75967ea2 |
| 3 | `restart-notice.sh`: the seq 2 publish passes the test key as `--trust-key`; publisher `publish --trust-key PUBKEY` verifies `--previous` against the given keys instead of `TRUSTED_KEYS` (the publish job never passes it) | #89, markus-wa/cssharp-gamedata#13 | spec-c c57ec91d; data repo 72ea9f16 |
| 4 | `suite.sh` shared queue, longest case first, warning for any cs2 the suite did not start | #89 | spec-c c57ec91d |
| 5 | kill-switch: the expected log accepts "carried forward from build …" | #93 | spec-c a8527fab |
| 6 | gamedata-feed: the same for the bundled-Gamedata lines | #95 | spec-c 8b67e63a |

5 and 6: the bundle is stamped 11288028 while the e2e server runs 11268945, so the kill and bundle lines say "carried forward from build …" (the same drift as spec C 19). Spec C 19 itself is not in hardening.3 and stays needs-triage.

Verification:

| Check | Result |
| --- | --- |
| Branch | `hardening/release-abcde` after 11fbcc28: test fixes via spec-d 04a3f191 and spec-e 24582c8a (#89, #90), ab2a5db2 (#93), 13b33bc9 (#95); D23 d8662e64; D25 8b486430 (the tag) |
| CI on 8b486430 | green, run 47306788426 |
| e2e 1.42.0.1, `eng/e2e/suite.sh --lanes 8` | 30 of 30 pass on the first run, no reruns |
| `css_dump_schema` | dumps on release-abcde with #94 (2510 classes, 537 enums). The crash seen on spec-d is spec E 12's bug, already fixed by #75: no ticket |

## hardening.4 (2026-12-04, 8984c427)

What's new over hardening.3 (release notes):
- Spec D 26 (#96): `HookSet::~HookSet` releases its hooks instead of unhooking them through the KHook instance Metamod already freed. Quit after `meta force_unload` exits 0 (was 139) in Plugin Mode and in Proxy Mode under Metamod; meta-unload.sh checks it.
- Spec D 27 (#97): `ConCommandManager::OnShutdown` nulls `m_global_cmd.callback_pre/post` after releasing them, so `~ConCommandInfo` no longer releases them again in static teardown (a double release that came from upstream). Quit after a failed .NET start exits 0 (was 139, also in hardening.2 and .3). fatal.sh requires exit 0 at quit, with a separate `--out` per case.

Known limits of hardening.4 (all in the release notes):
- The fast exit only applies once CounterStrikeSharp has stopped. After `meta force_unload`, or a start that fails after .NET started, exit runs the library destructors in full and may hang (spec D 20); it no longer crashes. Supervisors still need a kill timeout. Linux only.
- The Gamedata Feed is on by default (as in hardening.3's edited notes).
- C17 (IPv6 without IPv4 fallback), D11 (third-party coexistence inconclusive), and Proxy Mode, runtime tier0 and the fast exit Linux-only: unchanged from hardening.3.

Release process (new, Markus): the tag was cut optimistically, right after the merge, without waiting for the suite. The full suite ran on the tag afterwards; a failure would have gone into hardening.5, never a re-tag.

Verification:

| Check | Result |
| --- | --- |
| Branch | `hardening/release-abcde` after 8b486430: D26 48eec5f5 (spec-d f3322bc9), D27 8984c427 (spec-d 6b83bd13; the tag) |
| Before the tag | CI green on #96 and #97; the cases the fixes touch (fatal, meta-unload, fail-mode, coexistence) live on 1.42.0.1 |
| Tag build (Build & Publish) | run 47317548498 passed, 4 zips `…1.0.381-hardening-release-abcde.1.zip` |
| e2e 1.42.0.1 on the tag, `eng/e2e/suite.sh --lanes 8` | 30 of 30 pass on the first run, no reruns |
| Review+fix passes of #96 and #97 | no real problems; each only gained a spec-d merge |

## Consumer: PGL runtime pin

- PGL-ESPORTS/esportal-monorepo#1463 (the runtime repo/version settings, no-op until set): merged.
- PGL-ESPORTS/esportal-monorepo#1462 (pins the fork release, `cs2/css-hardening-preview`): was draft, held for hardening.3 (Markus, 2026-12-04: the quit A/B made D23 a requirement). Staging smoke on bundle `crispy2.pr1462.2026-12-04.bd359d21` (hardening.1) passed: game servers boot, bots play. When the next tag exists, move the pin and rerun the staging bundle. Bumped to hardening.4 (5edd8bd4, 10:37Z), out of draft, CI green, mergeable, no reviews yet; staging upload rerun 10:50Z. Prod keeps the Gamedata Feed on (Markus, 12:00Z). Left for Markus (PGL-ESPORTS/esportal-monorepo#1420 item 5): merge, cut a `cs2-plugin/rel-*` tag, select the bundle. Which bundle staging selects now is not checked here. Before any prod merge, treat the fork tag as immutable (never re-tag) or add a sha256 pin.
- Decided (Markus, 2026-12-04 12:00Z, comment on PGL-ESPORTS/esportal-monorepo#1462): prod keeps the Gamedata Feed on (the default, see hardening.3's known limits). The staging upload was rerun at 10:50Z; bundle selection is Markus's (above).
- PGL-ESPORTS/esportal-monorepo#1464 (docs fix): merged. Only CSharspy compiles against the runtime's API dll in `release_linux/`; PublicServerPulse and the harnesses compile against NuGet 1.0.381.
- In-game integration scenarios on hardening.1: 13 of 14 pass; `pgl_tac_freeze_edge` is flaky (fork 3 of 7, stock 2 of 2, machine load about 20 throughout; no code reason found). Its reruns moved to the idle-machine timing reruns (night of 2026-12-04).

## Process (Markus, 2026-12-04)

- Deterministic e2e runs use `eng/e2e/suite.sh` (fork #87, merged into spec-c acd50526, forward to spec-d 893bfb1f and spec-e e0ace3e8; queue #89, ports #91): one build, parallel lanes (`--lanes N`) each with its own ports, longest case first, one summary table (`summary.md`), each failure rerun once alone. Not agents.
- `eng/e2e/run.sh` (#91): rc 6 when the server is still alive 15 s after `quit`; a console write to a server that already died no longer kills run.sh with SIGPIPE.
- The tracker is written once per milestone, not per ticket (batch 9: hardening.2, batch 10: hardening.3, batch 11: hardening.4). Batch 9 was written by a Sonnet agent as a trial of markus-wa/claude-config#57.
- Release tags are optimistic (from hardening.4): tag right after the merge, then run the full suite on the tag; a failure goes into the next pre-release, never a re-tag.
- From 2026-12-04, agents' live e2e runs use their own home, lock and random ports, with no global lock. Only timing-sensitive runs take the global lock.
- A cheaper model for mechanical agents: markus-wa/claude-config#57.
- After a milestone tag: move the per-build checkouts (task below) and merge spec-c, spec-d and spec-e forward into release-abcde for the next release (suite.sh runs the e2e).

## Tasks

- [x] hardening.1 cut and published (pre-release)
- [x] hardening.2 cut and published (pre-release); known limits in the release notes (2026-12-04)
- [x] hardening.3 cut and published (pre-release, 2026-12-04): D23, D25, the test fixes; spec C 19 not included (needs-triage)
- [x] hardening.4 cut and published (pre-release, 2026-12-04): D26, D27; tagged optimistically, suite on the tag 30 of 30
- [x] Per-build checkouts moved: `~/.cache/cssharp-ci/fork` to `v1.0.381-hardening.2`, `~/.cache/cssharp-ci/main` to `hardening/release-abcde` 11fbcc28 (the first branch with D and E), each with a submodule update and a generator rebuild as in the cssharp-gamedata README (done 2026-12-04)
- [x] Per-build checkouts moved to hardening.3: `~/.cache/cssharp-ci/fork` to `v1.0.381-hardening.3`, `~/.cache/cssharp-ci/main` to `hardening/release-abcde` 8b486430 (Process: after a milestone tag). Then moved on to hardening.4 (the `v1.0.381-hardening.4` tag and 8984c427), generator rebuilt (done 2026-12-04)
- [ ] Idle-machine timing reruns (night of 2026-12-04): `pgl_tac_freeze_edge` about 10 runs each on fork and stock, and spec D 01's boot-time re-measure in the same window (hardening.2's e2e ran at load about 13; results come in a later batch)
- [x] PGL-ESPORTS/esportal-monorepo#1462 bumped to hardening.4 (5edd8bd4), staging upload rerun (10:50Z); Gamedata Feed stays on in prod (Markus)
- [ ] Markus merges PGL-ESPORTS/esportal-monorepo#1462, cuts a `cs2-plugin/rel-*` tag and selects the bundle
- [x] Gamedata Feed on or off for prod (Markus): on, decided 2026-12-04 12:00Z (comment on PGL-ESPORTS/esportal-monorepo#1462)
- [x] Spec D 26 (force_unload then quit exits 139): #96 merged, in hardening.4
- [x] Spec D 27 (quit after a failed .NET start exits 139): #97 merged, in hardening.4
- [ ] D11 checklist step 5 (third-party rerun on the hardening.2 candidate): Markus only. The per-build run for 11288028 already ran the third-party job on hardening.1: inconclusive (CS2Fixes / MultiAddonManager exit 139 in Plugin Mode too)

## Comments

- 2026-12-04 (main): Created from the tracker audit (batch 8). hardening.1 facts from the release session; hardening.2 and the timing reruns are running and get their results here.
- 2026-12-04 (main): Batch 9, hardening.2 milestone. Released (https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.2, tip f60e5655, pre-release, 4 zips). The published Linux zip booted with feed defaults: exact build 11268945 from the feed, key 46e04bbbeb56f109, smoke 281/0. e2e 29 of 32; the 3 failures are test-side, fixes go to hardening.3 with spec C 19. Open for Markus: the D11 step 5 rerun, and PGL-ESPORTS/esportal-monorepo#1462 on hardening.2 or .3. C18 progress is in spec C 18.
- 2026-12-04 (main): Batch 10, hardening.3 milestone. Released (https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.3, tip 8b486430, pre-release, never "Latest"). CI green (run 47306788426); e2e on 1.42.0.1, 8 lanes: 30 of 30 on the first run. New: D23 fast exit (quit hangs 22/24 → 0/23 Plugin, 21/24 → 0/23 Proxy) and D25. The quit A/B reframed D20: upstream's 139 at quit (D24) hid the hang that hardening.2 shows on 82% of quits under load. D26 (force_unload 139) is not in hardening.3. Open: PGL-ESPORTS/esportal-monorepo#1462 on hardening.3 (agent in progress, merging is Markus's), the D11 step 5 rerun (Markus), the quiet-machine timing reruns.
- 2026-12-04 (main): Batch 11, hardening.4 milestone. Released (https://github.com/markus-wa/CounterStrikeSharp/releases/tag/v1.0.381-hardening.4, tip 8984c427, pre-release; "Latest" stays v1.0.342). Tagged optimistically right after the merge (Markus's new process); tag build run 47317548498 passed, then the full e2e on the tag, 8 lanes: 30 of 30 on the first run. New: D26 (quit after force_unload 139 → 0) and D27 (quit after a failed .NET start 139 → 0; a double release from upstream, not a D23 regression). hardening.3's release notes were edited after publish: both 139s and the Gamedata Feed default are now known limits. Per-build checkouts at hardening.4. Open: PGL-ESPORTS/esportal-monorepo#1462 bump to hardening.4 (agent in progress); for Markus: Gamedata Feed on or off for prod, the staging bundle upload and selection, the D11 step 5 rerun; tonight's idle-machine timing reruns.
- 2026-12-04 (main): Batch 12, status check. PGL-ESPORTS/esportal-monorepo#1462 is on hardening.4 (5edd8bd4), out of draft, CI green, mergeable, unreviewed; staging upload rerun 10:50Z. Decision: prod keeps the Gamedata Feed on. Open for Markus: merge PGL-ESPORTS/esportal-monorepo#1462, `cs2-plugin/rel-*` tag, bundle selection; the D11 step 5 rerun.
