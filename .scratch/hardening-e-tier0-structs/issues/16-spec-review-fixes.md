# 16: Spec-level review fixes (spec E)

Spec: `.scratch/hardening-e-tier0-structs/spec.md`. From the spec-level review of PR #53 (full review in a local `tmp/spec-e-review.md`, not kept).

**What to build:** Fix the review's findings that are drift across tickets, in one PR, and bring #53's title and body up to date.

**Blocked by:** None

**Status:** resolved (PR #78, merged into `hardening/spec-e` as 9cf1a6b0)

**Tier:** found during the work (from the spec review)

**Size / risk:** S · low. Docs and one seam; no new behaviour.

- [x] 9 findings fixed: stale docs after 04–08, the 08 ↔ 11 chunk-read seam, the pending-report wording
- [x] #53 retitled and its body rewritten (still draft then)

## Comments

- 2026-12-04 (agent): PR #78, head 6cf9f282, CI green. Proposed tickets:
  - T1 tier0 hide list + e2e for the fallback and the `g_pMemAlloc` refusal (S, low-med): now ticket 17 (resolved).
  - T2 Windows live check of entity reads and the self-test report (human, with 10): under spec D ticket 22.
  - Optional `m_EntityList` Layout Binding (S, low): noted on 09.
