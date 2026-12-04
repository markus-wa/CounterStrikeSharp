# 19: A feed publish breaks fork CI until the bundle stamp is bumped

Spec: `.scratch/hardening-c-fast-fix/spec.md` (CI per build; bundled Gamedata, ticket 10). Found 2026-12-04, from the first feed publish after the bundle was generated (cssharp-gamedata#12, seq 2).

**What to build:** CI's gamedata step (`bundle.py check`) requires the committed `gamedata.json` to be the data repo's newest snapshot. So after cssharp-gamedata#12 published seq 2, every fork branch failed until fork #88 bumped the stamp (merged into `hardening/spec-c` d00478e1, then forward into spec-d 543266b4, spec-e b60829b0 and release-abcde 11fbcc28). The content was identical to the previous snapshot; only the `sourceRevision` stamp changed (11268945 to 11288028). release-abcde needed the same bump for hardening.3 (done, 11fbcc28). Two options:

- The per-build job opens the fork's bundle-bump PR together with the data PR.
- `check` accepts the newest snapshot as of the branch's pinned data ref (`GAMEDATA_REF`) instead of the data repo's `main`.

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (found during the work)

**Size / risk:** S · low.

- [ ] A feed publish does not turn fork CI red until someone bumps the stamp by hand (one of the two options)
