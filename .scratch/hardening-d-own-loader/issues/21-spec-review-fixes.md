# 21: Spec-level review fixes (spec D)

Spec: `.scratch/hardening-d-own-loader/spec.md`. From the spec-level review of PR #52 (`hardening/spec-d` 333b7da3; full review `tmp/spec-d-review.md`).

**What to build:** Fix the review's findings that are code or comment drift across tickets, in one commit.

**Blocked by:** None

**Status:** resolved (PR #80, merged into `hardening/spec-d` as 429edfbf)

**Tier:** found during the work (from the spec review)

**Size / risk:** S · low. Dead code, comments and docs; no behaviour change.

- [x] Dead `AllPluginsLoadedGate::Start()` and its test removed (superseded by 18)
- [x] `ICore::Start` doc, the Proxy's fail-open "one line" comments, ABI examples 3/2 → 4, e2e quit notes naming ticket 20, the `own_khook.cmake` archive-name comment, comment reflow and tense

## Comments

- 2026-12-04 (agent): Fixed in one commit, PR #80. Not fixed there, for Markus:
  - ADR-0005 Consequences: "only Proxy Mode can't unload" holds in both modes since 18. Done on hardening/plan (3fd3d6f8).
  - 10's box "documented in the install docs (12)": already ticked (done by 12, PR #64).
  - Human: release checklist step 5 (third-party plugins; run 2026-12-04, inconclusive, see 11); Windows Plugin Mode smoke with the split (ticket 22).
