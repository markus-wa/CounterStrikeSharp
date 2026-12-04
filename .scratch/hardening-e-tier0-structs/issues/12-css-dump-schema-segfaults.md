# 12: `css_dump_schema` segfaults the server (pre-existing)

Spec: `.scratch/hardening-e-tier0-structs/spec.md` (Layout checks: the schema system). Found in 03 and its review.

**Problem:** Running `css_dump_schema` crashes the server (`Segmentation fault`). It reproduces on the `hardening/spec-e` base before 03 (88dd5b4f) and at 1aa7aa4f (e2e `--exec css_dump_schema`), so no spec E ticket caused it. Not checked when filed (answered below): whether it reproduces on upstream `main` and on 1.42.0.1 only, or whether 08's `SchemaClassInfoData_t` self-test passes while the dump still crashes (which would point at a schema struct the self-test doesn't cover).

**Blocked by:** None

**Status:** resolved (PR #75, merged into `hardening/spec-e` as fdb02aca)

**Tier:** found during the work (from 03)

**Size / risk:** S–M · low–med. Root cause unknown; may be a schema-system layout the self-tests don't cover.

- [x] Root cause found and recorded in this ticket (incl. whether upstream `main` crashes too)
- [x] `css_dump_schema` writes the dump and the server stays up, or the failing part fails soft with a reason

## Comments

- 2026-12-04 (agent): Root cause: a schema type scope also declares types it only knows by name. A field refers to them, but no module registered a binding, so `CSchemaType_DeclaredClass::m_pClassInfo` is null. On 1.42.0.1 (build 14201), `!GlobalTypes` declares `Attribute_t` that way (1 of 1761 global declared classes; libserver.so's 750 are all bound). The dump pushed the null into its class list and read `m_nNumFields` through it (core: `css_dump_schema_callback+1398`, `movzwl 0x24(%rax)`, rax=0, list index 1426 of 2511). Upstream `main` has the same bug: the function is unchanged, and the six schema/Utl headers it reads are identical between upstream's s2sdk 58bebeb6 and the e2e's ccd5b3e1. The null is the game's data. A live upstream-main build was skipped as not cheap: main has no e2e harness or Native Tests plugin, and building it would rebuild the shared native build dir for every agent. Not a layout problem: the 2510 other classes, 537 enums and both scope maps read fine, so 08's `SchemaClassInfoData_t` self-test (which reads via `FindDeclaredClass`) passes correctly and was not extended. Fix (PR #75): the dump skips declared types without a binding and names them (`Schema dumped to …: 2510 classes, 537 enums; 1 declared without a binding, skipped: Attribute_t`). Empty scope maps no longer read `Element(InvalidIndex)`. Verified live: server stays up, `schema.json` 2.9 MB, valid JSON. The `layouts.sh` e2e has a new case for it. Merged hardening/spec-e 11543a4e (E15) into the branch at debfaf81 and checked again: CI green, e2e dump plus smoke 279 passed / 0 failed / 4 skipped, server stayed up.
