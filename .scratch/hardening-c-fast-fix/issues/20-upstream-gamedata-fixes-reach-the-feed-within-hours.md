# 20: Upstream Gamedata fixes reach the feed within hours

Spec: `.scratch/hardening-c-fast-fix/spec.md` (Hosting and publishing: upstream intake; CI per build: notification). Found 2026-12-04, from the backtest check of what fork #86 plus PGL-ESPORTS/esportal-monorepo#1462 deliver.

**Problem:** C's value for PGL is that an upstream Gamedata fix reaches servers as a feed push instead of a bundle. The backtest credits C with −6 bundles and −700 h blocked in Aug–Nov 2026 (backtest incidents 35 and 37), assuming the push lands about when upstream releases the fix. Today it lands when Markus notices and merges:

- Upstream intake (ticket 14, `tools/upstream_intake.py`) runs only when the fork syncs upstream, and fork syncs are manual. Ticket 14 skipped the automatic trigger. Signature fixes come from upstream (the per-build job only re-derives slots), so this is the path for fixes like backtest incidents 35 and 37.
- The data-repo PR is the only notification (spec: "Discord webhook comes later"). Nothing pages anyone when a PR opens at 03:00.

**What to build:**

1. A systemd user timer next to the per-build job's that runs upstream intake against upstream `main`'s and latest release's `gamedata.json` every 15 min, opening the data-repo PR on any difference (idempotent: one open PR per upstream commit).
2. A notification when any data-repo PR opens (per-build or intake): Discord webhook or phone push, one per PR, with the PR link and whether its boot checks passed.
3. Record a merge target in the data repo README (human policy, e.g. "intake PRs merged within 4 h when the per-build boot is green").

**Not building:** auto-merge or auto-publish (T2, ideal stack; spec: "No auto-merge"). Upstream signature re-derivation.

**Blocked by:** None. Laptop-hosted like ticket 11; ticket 18 (build detection) is separate.

**Status:** ready-for-agent (1, 2); ready-for-human (3: the merge target)

**Tier:** must for PGL (C's rollout gain depends on it); later for the spec

**Size / risk:** S · low. Laptop stopgap: a sleeping laptop delays intake (`shortcut:` until the per-build host moves off the laptop).

- [ ] Replay: an upstream `gamedata.json` commit (e.g. v1.0.375's for backtest incident 35) gets its intake PR within one timer period, with no human step
- [ ] No upstream change → no PR, no notification
- [ ] Opening a data-repo PR sends exactly one notification with the PR link
- [ ] Merge target written in the data repo README

## Comments

- 2026-12-04 (main): Linked from PGL-ESPORTS/esportal-monorepo#1420 (item 5, Linked work).
