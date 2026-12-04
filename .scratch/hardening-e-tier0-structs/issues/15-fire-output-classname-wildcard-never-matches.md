# 15: Entity output hooks on (classname, "*") never fire (pre-existing upstream bug)

Spec: `.scratch/hardening-e-tier0-structs/spec.md`. Found in 11's review (out of scope there). Base branch: `hardening/spec-e`.

**Problem:** `DetourFireOutputInternal` (`src/core/managers/entity_manager.cpp`) builds its search keys from `("*", output)`, `("*", "*")` and `(caller classname, output)`, but the line meant to add `(caller classname, "*")` constructs `OutputKey_t(callerClassname, "*");` and discards it instead of pushing it into `vecSearchKeys`. So a plugin's `HookEntityOutput("<classname>", "*", …)` registers but never fires. Upstream `main` has the same line; 11 kept it unchanged.

**What to build:** Push `OutputKey_t(callerClassname, "*")` into `vecSearchKeys`, so (classname, "*") hooks fire. Behaviour change for plugins: hooks that silently never fired start firing.

**Blocked by:** None

**Status:** resolved (PR #74, merged into `hardening/spec-e` as 11543a4e)

**Tier:** found during the work (from 11's review)

**Size / risk:** S · low. One line; the risk is plugins that registered such a hook and relied on it never firing.

- [x] Live test: a hook on (classname, "*") fires once per output of that class, alongside ("*", output) and (classname, output) hooks
- [x] Changelog or docs note the behaviour change

## Comments

- 2026-12-04 (agent): Fixed on `spec-e/15-fire-output-wildcard` (4ee81464), draft PR #74 into `hardening/spec-e`. One line: `vecSearchKeys.push_back(OutputKey_t(callerClassname, "*"))`. The other three documented combinations (`(cls, out)`, `("*", out)`, `("*", "*")`) were already searched; checked live. Also fixes `HookSingleEntityOutput(entity, "*", …)`, which registers `(DesignerName, "*")`. Test: native theory `EntityIOTests.HookEntityOutput_Wildcards_FireOnceForMatchingOutput` over all four combinations, checked by `eng/e2e/cases/entity-io.sh` in both scenarios (valid: fire once; Binding broken: zero). Red before the fix: only `(prop_dynamic, "*")` failed; green after: both entity-io scenarios exit 0. Changelog: the commit subject is the git-cliff changelog line, body names the behaviour change; the managed XML docs already document `*` for both arguments, so no doc change.
