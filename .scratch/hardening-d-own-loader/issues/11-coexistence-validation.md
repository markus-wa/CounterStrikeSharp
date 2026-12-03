# 11: Coexistence validation with Metamod plugins

Spec: `.scratch/hardening-d-own-loader/spec.md` (KHook, Testing Decisions → live matrix).

**What to build:** Run and record the full live matrix from the spec on Linux (Plugin Mode unchanged; Proxy Mode without Metamod; under Metamod with CS2Fixes and MultiAddonManager; Metamod core removed; line lost; wrong order; core failure). The run covers:
- GameFrame, ClientCommand and map change in all plugins
- `meta unload` of CS2Fixes, then of the Bootstrap, then server shutdown, all without crashes
- confirmation that CounterStrikeSharp's own KHook is never freed

Turn the matrix into a per-release checklist under `.scratch/hardening-d-own-loader/release-checklist.md`, and document the hook-order difference for plugin authors.

**Blocked by:** 06, 07

**Status:** ready-for-human

**Tier:** 3 dependent add-on · must

**Size / risk:** M · med-high. Live servers with third-party plugins; teardown order across two KHook instances is only inferred.

- [ ] All matrix rows pass, results recorded with build id and plugin versions
- [ ] Release checklist committed
- [ ] Hook-order note in the plugin docs (08's page)

## Comments

- 2026-12-03 (agent): Carried from 06 (PR #59, ACs 1–2 partly met):
  - Run CS2Fixes + MultiAddonManager next to CounterStrikeSharp in Proxy Mode under Metamod: all load, `meta list` shows the Bootstrap, and `Utilities.MetaFactory("MultiAddonManager003")` returns non-null during CounterStrikeSharp plugin load. The case asserts it when `CSS_E2E_MM_ADDONS` lists a MultiAddonManager dir: `CSS_E2E_MM_ADDONS="<extracted cs2fixes> <extracted mam>" eng/e2e/cases/proxy-mode.sh --no-build`. The Source2ZE steamrt3 releases (CS2Fixes v2.2.1, MultiAddonManager v1.7.5) are extracted under `~/.cache/cssharp-e2e/mmplugins/`. The agent wasn't allowed to load third-party release binaries, so this needs a human.
  - The same run covers D02's concern: Metamod's `KHook::Shutdown` dropping the core's outer hooks. 06 found it unreachable at quit with CounterStrikeSharp alone (the Proxy's Shutdown thunk removes the core's hooks first); unverified with CS2Fixes' hooks.
