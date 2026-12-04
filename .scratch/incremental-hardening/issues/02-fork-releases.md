# 02: Fork releases (workstream F) and the PGL consumer bump

Split out of `01-bundle-cut-followups.md` candidate 1 (F) on 2026-12-04, once the first release was cut. Tracks each fork pre-release tag, what it carries, its known limits and the PGL runtime pin that consumes it.

**Status:** in-progress (hardening.2 being cut; the consumer bump waits for it)

## Releases

| Tag | Carries | Branch / PR | Status |
| --- | --- | --- | --- |
| `v1.0.381-hardening.1` | specs A + B + FailMode (A16) on upstream v1.0.381 | `hardening/release-ab` (2112f355), PR markus-wa/CounterStrikeSharp#40 (into fork `main`; merging is a separate decision) | released 2026-12-03 as a pre-release; v1.0.342 stays "Latest". Zip names say `1.0.381-hardening-release-ab.1` (GitVersion takes the branch name, not the tag) |
| `v1.0.381-hardening.2` | release-ab + `hardening/spec-d` + `hardening/spec-e` (both carry spec C since 646392bd / 02d608d9), so specs A–E | `hardening/release-abcde` | in progress (agent running): draft PR, tests, CI, e2e, then the tag as a pre-release like hardening.1. Details follow |

Known limits of hardening.2:
- The quit hang (spec D 20) is not mitigated: spec D 23 (fast exit at quit) is later and not in hardening.2. To list in the release notes.

## Consumer: PGL runtime pin

- PGL-ESPORTS/esportal-monorepo#1463 (the runtime repo/version settings, no-op until set): merged.
- PGL-ESPORTS/esportal-monorepo#1462 (pins the fork release, `cs2/css-hardening-preview`): draft, on hold until hardening.2 or .3 (Markus, 2026-12-04). Staging smoke on bundle `crispy2.pr1462.2026-12-04.bd359d21` (hardening.1) passed: game servers boot, bots play. When the next tag exists, move the pin and rerun the staging bundle. Before any prod merge, treat the fork tag as immutable (never re-tag) or add a sha256 pin.
- In-game integration scenarios on hardening.1: 13 of 14 pass; `pgl_tac_freeze_edge` is flaky (fork 3 of 7, stock 2 of 2, machine load about 20 throughout; no code reason found).

## Tasks

- [x] hardening.1 cut and published (pre-release)
- [ ] hardening.2 cut and published (pre-release); known limits in the release notes
- [ ] Quiet-machine timing reruns: `pgl_tac_freeze_edge` about 10 runs each on fork and stock, and spec D 01's boot-time re-measure in the same window (in progress, agent waiting for a quiet window; results follow)
- [ ] #1462 moved to the next tag, staging bundle rerun, then Markus decides stage-only vs merge

## Comments

- 2026-12-04 (main): Created from the tracker audit (batch 8). hardening.1 facts from the release session; hardening.2 and the timing reruns are running and get their results here.
