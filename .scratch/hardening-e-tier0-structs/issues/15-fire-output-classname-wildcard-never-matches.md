# 15: Entity output hooks on (classname, "*") never fire (pre-existing upstream bug)

Spec: `.scratch/hardening-e-tier0-structs/spec.md`. Found in 11's review (out of scope there). Base branch: `hardening/spec-e`.

**Problem:** `DetourFireOutputInternal` (`src/core/managers/entity_manager.cpp`) builds its search keys from `("*", output)`, `("*", "*")` and `(caller classname, output)`, but the line meant to add `(caller classname, "*")` constructs `OutputKey_t(callerClassname, "*");` and discards it instead of pushing it into `vecSearchKeys`. So a plugin's `HookEntityOutput("<classname>", "*", …)` registers but never fires. Upstream `main` has the same line; 11 kept it unchanged.

**What to build:** Push `OutputKey_t(callerClassname, "*")` into `vecSearchKeys`, so (classname, "*") hooks fire. Behaviour change for plugins: hooks that silently never fired start firing.

**Blocked by:** None

**Status:** needs-triage

**Tier:** later (proposed)

**Size / risk:** S · low. One line; the risk is plugins that registered such a hook and relied on it never firing.

- [ ] Live test: a hook on (classname, "*") fires once per output of that class, alongside ("*", output) and (classname, output) hooks
- [ ] Changelog or docs note the behaviour change
