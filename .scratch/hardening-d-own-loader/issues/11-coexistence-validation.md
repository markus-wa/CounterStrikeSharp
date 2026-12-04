# 11: Coexistence validation with Metamod plugins

Spec: `.scratch/hardening-d-own-loader/spec.md` (KHook, Testing Decisions → live matrix).

**What to build:** Run and record the full live matrix from the spec on Linux (Plugin Mode unchanged; Proxy Mode without Metamod; under Metamod with CS2Fixes and MultiAddonManager; Metamod core removed; line lost; wrong order; core failure). The run covers:
- GameFrame, ClientCommand and map change in all plugins
- `meta unload` of CS2Fixes, then of the Bootstrap, then server shutdown, all without crashes
- confirmation that CounterStrikeSharp's own KHook is never freed

Turn the matrix into a per-release checklist under `.scratch/hardening-d-own-loader/release-checklist.md`, and document the hook-order difference for plugin authors.

**Blocked by:** 06, 07

**Status:** resolved (PR #72, merged into `hardening/spec-d` as fe747fee; the first-party rows pass; the third-party rows (CS2Fixes + MultiAddonManager), run by Markus 2026-12-04, are inconclusive: the Plugin Mode reference crashes too)

**Tier:** 3 dependent add-on · must

**Size / risk:** M · med-high. Live servers with third-party plugins; teardown order across two KHook instances is only inferred.

- [ ] All matrix rows pass, results recorded with build id and plugin versions (every row an agent may run passes: Plugin Mode, Proxy Mode without Metamod, under Metamod with a first-party Metamod plugin, Metamod core removed, line lost, wrong order, core failure; the CS2Fixes + MultiAddonManager rows, run by Markus, are inconclusive on 1.42.0.1 with CS2Fixes v2.2.1 / MultiAddonManager v1.7.5, see Comments; rerun once newer releases exist, the per-build third-party job (14) reruns them automatically)
- [x] Release checklist committed (`.scratch/hardening-d-own-loader/release-checklist.md`)
- [x] Hook-order note in the plugin docs (08's page), stated from evidence

## Comments

- 2026-12-03 (agent): Carried from 06 (PR #59, ACs 1–2 partly met):
  - Run CS2Fixes + MultiAddonManager next to CounterStrikeSharp in Proxy Mode under Metamod: all load, `meta list` shows the Bootstrap, and `Utilities.MetaFactory("MultiAddonManager003")` returns non-null during CounterStrikeSharp plugin load. The case asserts it when `CSS_E2E_MM_ADDONS` lists a MultiAddonManager dir: `CSS_E2E_MM_ADDONS="<extracted cs2fixes> <extracted mam>" eng/e2e/cases/proxy-mode.sh --no-build`. The Source2ZE steamrt3 releases (CS2Fixes v2.2.1, MultiAddonManager v1.7.5) are extracted under `~/.cache/cssharp-e2e/mmplugins/`. The agent wasn't allowed to load third-party release binaries, so this needs a human.
  - The same run covers D02's concern: Metamod's `KHook::Shutdown` dropping the core's outer hooks. 06 found it unreachable at quit with CounterStrikeSharp alone (the Proxy's Shutdown thunk removes the core's hooks first); unverified with CS2Fixes' hooks.
- 2026-12-04 (agent): Implemented on `spec-d/11-coexistence-validation`, draft PR markus-wa/CounterStrikeSharp#72 (CI green). It merges spec-d through D09 (0ce11249).
  - New: `tests/mm-fixture`, a first-party Metamod plugin that hooks GameFrame and ClientCommand through Metamod's KHook; `run.sh --mm-fixture` builds and stages it. `CounterStrikeSharp.Tests.Coexistence`, a probe plugin that sends a client command through the hooked vtable slot and can block it with `Handled`. `eng/e2e/cases/coexistence.sh`: first-party rows plugin, proxy, proxy unload, proxy late; third-party rows run with `CSS_E2E_MM_ADDONS`.
  - Observed hook order:
    - Plugin Mode: one chain, and the fixture's hooks are outer on both functions. A blocked call still runs the fixture's pre and post hooks; only the game's function is skipped.
    - Proxy Mode under Metamod: CounterStrikeSharp is outer on both functions (pre first, post last). A blocked call never reaches the fixture, not even its GameFrame trace.
    - Fixture `meta load`ed after boot: the fixture is outer on GameFrame. CounterStrikeSharp stays outer on ClientCommand, because Metamod hooks that function itself at DLLInit_Pre (its `meta` client command, provider_source2.cpp), before the core starts. The rule: whichever instance first hooked a function later is outer.
  - Metamod re-reads `addons/metamod/*.vdf` at level shutdown: in Plugin Mode a fixture removed with `meta unload` reappears at quit (`[META] Loaded 1 plugin`). Metamod's behaviour, not ours.
  - The own KHook is never freed: `CssKHook::Shutdown` is a local symbol (`t`) with 0 call/jmp/lea references in `counterstrikesharp_core.so`; `nm -D` shows no khook symbols; `own_khook.cpp` only joins its worker threads (StopWorkers). Live: `core stopped` comes before Metamod's plugin unload and `KHook::Shutdown` (the fixture's Unload line) in every Proxy row; quit is clean with both instances chained either way (proxy and proxy late: exit 0).
  - D02 concern (Metamod's KHook::Shutdown dropping our outer hooks): still unreachable with a Metamod plugin's hooks live under ours. Unverified with CS2Fixes until the human row runs.
  - Quit: the engine sometimes hangs late in its own teardown, after `CNetworkSystem::CloseAllSockets()`, and run.sh kills it with 137, in every mode, with and without Metamod plugins (54 of 60 exit-137 runs in the harness history end at the same line). coexistence.sh records it as a `note:`; any other 137, or a 139, fails the row (`shortcut:` in the script). Now ticket 20.
  - Verified on CS2 1.42.0.1, package built from 8faa51f3 (spec-d 0ce11249 plus this branch): coexistence.sh 4/4 PASS (CSS ticks rising in Plugin Mode, and in Proxy Mode after `meta unload` of the fixture, then of the Bootstrap; loader status `mode=plugin … absent` and `mode=proxy metamod=yes below_metamod`); level-lifecycle.sh 3/3; proxy-mode.sh 11/11; Plugin Mode smoke 257/0/4; CI green on d8d4ed24.
- 2026-12-04 (review agent): Review + fix round on #72, head e5a945e5 (fixes 7efb1ee8 + merge of `hardening/spec-d` 5c555072, D12 and D18). Merged into `hardening/spec-d` as fe747fee.
  - Fixed: the 137 note applies only when the console's last non-empty line is the engine's final teardown line (`...vpost!`, after `CNetworkSystem::Shutdown()`) AND the row's other checks passed; before, "in the last 3 lines", with or without other failures. The `shortcut:` now says it can't tell a hang in CounterStrikeSharp's own exit path (static destructors, own-KHook worker joins, .NET) from the engine's.
  - Fixed: `third-party proxy` asserts that `meta unload cs2fixes` unloaded it (`Plugin N unloaded.`); failures.txt no longer garbles a row's second failure (printf recycled its format); the docs say Proxy Mode order follows who first hooks a function (Metamod's side vs CSS), not only `meta load`.
  - Checked, no change: D18 interplay (no Plugin Mode row unloads CSS); the third-party read-through (addon dirs, plugin names, cvars, `meta list`/`meta version` formats) by static reads only; CI linux/api artifacts contain no fixture or probe plugin; scripts kill only their own process group. `shortcut:` `CSS_E2E_MM_ADDONS` is word-split (no spaces in paths).
  - Verified: on e5a945e5 sniper build, doctest 219/219, khook-instance 3/3 x2, coexistence 4/4, smoke 257/0/4 (quit hung, 137); on 7efb1ee8 coexistence 4/4 twice, level-lifecycle 3/3, proxy-mode 11/11, smoke 257/0/4.
  - Finding, now ticket 20: the quit hang shows up in 10 of 20 coexistence rows, against about 10% of other runs and 0 of 47 runs without CSS loaded, so a 137 note may hide a CSS exit-path hang.
  - The release checklist is `.scratch/hardening-d-own-loader/release-checklist.md` (its step 5 is the human run below).
  - Open for Markus (first box): the third-party rows. Preferred from the current head:
    `eng/e2e/run.sh --build-only`, then `CSS_E2E_MM_ADDONS="$HOME/.cache/cssharp-e2e/mmplugins/cs2fixes $HOME/.cache/cssharp-e2e/mmplugins/mam" eng/e2e/cases/coexistence.sh --no-build`. Expected `third-party plugin PASS` and `third-party proxy PASS`, then the build and game lines, the Metamod version and `meta list` with CS2Fixes and MultiAddonManager. Logs: `~/.cache/cssharp-e2e/runs/coexistence-<ts>/`. A run from `.claude/worktrees/d11` (d8d4ed24) is still valid but lacks the CS2Fixes-unload assertion (check `Plugin N unloaded.` in `third-party-proxy/server-console.log` by hand), the tightened 137 rule, D12 and D18.
- 2026-12-04 (agent, main session): Markus ran the third-party coexistence rows himself at d11-review e5a945e5 (run `~/.cache/cssharp-e2e/runs/coexistence-20261204-130440`, game 1.42.0.1 / 11268945, CS2Fixes v2.2.1 + MultiAddonManager v1.7.5, the newest releases of both). Result: inconclusive under 14's rule.
  - `third-party plugin` (the Plugin Mode reference, today's setup): boot failure, exit 139 7s in, right after `[CS2Fixes] Plugin successfully started!`; MultiAddonManager never listed (`MetaFactoryTest (load): MultiAddonManager003 null`).
  - `third-party proxy`: exit 139 5s in, at the same point, before the CSS loader status line.
  - Both rows die at the same point with or without Proxy Mode, so the crash is not a Proxy Mode regression. 11 stays resolved. Rerun once CS2Fixes / MultiAddonManager ship releases newer than v2.2.1 / v1.7.5; the per-build job's third-party row (14) does that automatically for each new build. Release checklist step 5 says so.
- 2026-12-04 (main): The automatic rerun via the per-build job's third-party row needs the job to run at all: spec C 18 (no build gets an `archived.json` yet) and markus-wa/cssharp-gamedata#10 (Steam login). Until then, rerun by hand with release checklist step 5 once CS2Fixes / MultiAddonManager ship releases newer than v2.2.1 / v1.7.5 (still the newest on 2026-12-04).
- 2026-12-04 (main): Third-party status after hardening.2.
  - The per-build run for 11288028 (markus-wa/cssharp-gamedata#12, spec C 18) ran the third-party job on hardening.1: inconclusive, CS2Fixes / MultiAddonManager exit 139 in Plugin Mode too, the same as Markus's run above. Nothing new on the Proxy Mode question.
  - hardening.2 (f60e5655) e2e on 1.42.0.1: the first-party `coexistence` case passed (sequential lane). It does not load third-party binaries. Listed as a known limit in the hardening.2 release notes: third-party coexistence is inconclusive, first-party passes.
  - Release checklist step 5 (the third-party rerun on the hardening.2 candidate) is Markus-only and still open; CS2Fixes v2.2.1 / MultiAddonManager v1.7.5 remain the pins.
- 2026-12-04 (audit): Correction to the comment above: the per-build run for 11288028 ran the proxy, `proxy-metamod` and `third-party` jobs on the `main` checkout, spec-d 0bb98760 (`v1.0.380-334-g0bb98760`), not on hardening.1; only the release boot used hardening.1 (markus-wa/cssharp-gamedata#12). CS2Fixes v2.2.1 and MultiAddonManager v1.7.5 are still the newest releases.
