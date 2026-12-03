# 12: `css_dump_schema` segfaults the server (pre-existing)

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks: the schema system). Found in 03 and its review.

**Problem:** Running `css_dump_schema` crashes the server (`Segmentation fault`). It reproduces on the `hardening/spec-e` base before 03 (88dd5b4f) and at 1aa7aa4f (e2e `--exec css_dump_schema`), so no spec E ticket caused it. Not checked yet: whether it reproduces on upstream `main` and on 1.42.0.1 only, or whether 08's `SchemaClassInfoData_t` self-test passes while the dump still crashes (which would point at a schema struct the self-test doesn't cover).

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** S–M · low–med. Root cause unknown; may be a schema-system layout the self-tests don't cover.

- [ ] Root cause found and recorded in this ticket (incl. whether upstream `main` crashes too)
- [ ] `css_dump_schema` writes the dump and the server stays up, or the failing part fails soft with a reason
