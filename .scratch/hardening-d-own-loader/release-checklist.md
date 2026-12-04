# Release checklist: Plugin Mode and Proxy Mode (spec D, live matrix)

Run per release candidate, on Linux, against the CS2 build the release targets. The per-build CI (ticket 14: the data
repo's `tools/per_build.py` on the laptop) runs a Proxy Mode boot, the first-party coexistence rows and the third-party
rows on every new CS2 build; this checklist is the per-release run. Record the result in the release PR: each step's pass/fail, the build line
(`results.txt` / `summary.txt`: commit, s2sdk), the game build (`steam.inf` PatchVersion) and the Metamod and plugin
versions (`meta list`).

Setup: a pristine dedicated server at `$CSS_E2E_SERVER_SRC` (default `~/.cache/cs2-14201`), Docker for the sniper
build, and .NET. Each case prints the output dir of every run (`~/.cache/cssharp-e2e/runs/...`). Run the steps in order:
only the first one builds.

| # | Command | Covers (spec live matrix row) | Expected |
| --- | --- | --- | --- |
| 1 | `eng/e2e/run.sh --require-smoke-pass` | 1 Plugin Mode, unchanged install | exit 0, smoke `failed 0` |
| 2 | `eng/e2e/cases/proxy-mode.sh --no-build` | 1 Plugin Mode (HostMode Plugin); 2 Proxy Mode without Metamod (boot, smoke, GameFrame via timers, core stops at quit); 3 Proxy Mode under Metamod (handover, MetaFactory at plugin load, `meta unload`/`meta load` of the Bootstrap); 4 Metamod core removed; 7 core failure (missing core, wrong ABI: fail open; with `-css_fail_closed`: exit 1 before a map loads); Proxy that cannot load the real server falls back to Plugin Mode; 5 line lost (Plugin Mode, `Loader status: mode=plugin … gameinfo=absent`); 6 wrong order (`gameinfo=above_metamod`, loud warning). Every case checks the `Loader status:` line and `status/loader.json` | exit 0; every `== proxy-mode:` case ends in `status: ok` |
| 3 | `eng/e2e/cases/level-lifecycle.sh --no-build` | Map change in all modes (Plugin, Proxy, Proxy under Metamod); event-order parity | exit 0; the same `[LevelLifecycle]` sequence in all three modes |
| 3b | `eng/e2e/cases/meta-unload.sh --no-build` | `meta unload` of CounterStrikeSharp in Plugin Mode: refused with the reason, console keeps working, smoke passes after it; `meta force_unload` documented as unsupported (ticket 18) | exit 0; every `== meta-unload:` case ends in `status: ok` |
| 3c | `eng/e2e/cases/write-path.sh --no-build` | Default write path in all modes (Plugin, Proxy, Proxy under Metamod; ticket 19): `tv_record` demo in `csgo/`, `writeid` writes `csgo/cfg/banned_user.cfg`, no search path of the Proxy after the core starts, map change, quit | exit 0; every `== write-path:` mode ends in `exit: 0` |
| 4 | `eng/e2e/cases/coexistence.sh --no-build` | 1 and 3 with a first-party Metamod plugin (tests/mm-fixture) on slots CounterStrikeSharp hooks: GameFrame and ClientCommand in both, also after a map change; hook order (Plugin Mode: one chain, a blocked call still reaches Metamod plugins; Proxy Mode: CounterStrikeSharp outer, a blocked call never reaches them; a Metamod plugin `meta load`ed later is outer on GameFrame, not on ClientCommand, which Metamod itself hooks); `meta unload` of the Metamod plugin, then of the Bootstrap, then quit; quit with both KHook instances chained either way | exit 0; table shows `plugin`, `proxy`, `proxy unload`, `proxy late` all `PASS` (`note:` lines are fine, see below) |
| 5 (human) | `CSS_E2E_MM_ADDONS=$(eng/e2e/fetch-mm-addons.sh ~/.cache/cssharp-e2e/mmplugins) eng/e2e/cases/coexistence.sh --no-build`, then the same variable with `eng/e2e/cases/proxy-mode.sh --no-build` | 3 with CS2Fixes and MultiAddonManager: all load; their cvars exist; `MetaFactory("MultiAddonManager003")` non-null at plugin load; GameFrame and ClientCommand pass through the shared Metamod chain; map change; `meta unload cs2fixes` (checked: `Plugin N unloaded.`), then of the Bootstrap, then quit: no crash | exit 0; table shows `third-party plugin` and `third-party proxy` `PASS`, then the build, game build, Metamod version and `meta list` with CS2Fixes and MultiAddonManager versions |

Step 5 loads third-party release binaries, so a human runs it (agents must not). The releases are pinned with their
sha256 in `eng/e2e/mm-addons.txt` (Linux steamrt3 builds); `eng/e2e/fetch-mm-addons.sh DEST` downloads and verifies
them, extracts each into its own empty dir under DEST and prints the value `CSS_E2E_MM_ADDONS` takes. To test newer
releases, bump the pins first.

Last run 2026-12-04 (Markus, 1.42.0.1, CS2Fixes v2.2.1, MultiAddonManager v1.7.5, the newest releases): inconclusive,
both third-party rows crash at boot right after CS2Fixes starts, the Plugin Mode reference row too, so not a Proxy Mode
regression (ticket 11). Rerun step 5 once CS2Fixes and MultiAddonManager have newer releases; the per-build job's
third-party row reruns automatically for each new CS2 build.

Logs: `~/.cache/cssharp-e2e/runs/coexistence-<timestamp>/` holds `results.txt` (the table), `failures.txt` (one line
per failed check) and one dir per row with `server-console.log`, `summary.txt`, `hook-order.txt` (the probe and fixture
lines in console order).

When a row fails:
- A third-party plugin that is not listed as running in **both** third-party rows: it doesn't support this game build
  (not a CounterStrikeSharp issue). Only in `third-party proxy`: a Proxy Mode regression.
- `server exit code N at quit`: a crash or hang at shutdown in that row (check the console tail for a signal).
- `note: <row>: the server hung after the engine's last teardown line and was killed (137)`: not counted as a failure.
  The server sometimes hangs after its last console line (`Forgot to remove resource type manager for type vpost!`, also
  the last line of every clean quit), in every mode with CounterStrikeSharp loaded, with and without Metamod plugins
  (none of ~63 runs without CounterStrikeSharp loaded). Cause (ticket 20): in `exit()`, a tier0 static destructor tearing
  down the engine's mimalloc heap spins on a corrupted thread-free list; the .NET runtime CounterStrikeSharp hosts
  allocates on that heap from threads still alive at exit. It is a note only when that is the last line and the row's
  other checks passed; any other exit-137, or a 139, fails the row (139 at quit has only been seen after
  `meta force_unload` or an unload and reload). This note applies to hardening.2 and earlier only: from hardening.3,
  ticket 23's fast exit ends the process without that teardown, and coexistence.sh fails any non-zero exit at quit.
- `meta unload` of CounterStrikeSharp in Plugin Mode is refused (ticket 18, step 3b); no coexistence row unloads it in
  Plugin Mode. In Proxy Mode it only withdraws Metamod's API (`proxy unload`, `third-party proxy`).
