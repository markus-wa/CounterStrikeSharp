# 07: Level lifecycle parity in Proxy Mode

Spec: `.scratch/hardening-d-own-loader/spec.md` (Level lifecycle in Proxy Mode).

**What to build:** The own host hooks loop-mode `LoopInit`/`LoopShutdown` at the points Metamod's provider uses, and drives level start/end, `OnMapStart` and `OnMapEnd` from them. All-plugins-loaded fires at the later of "core start done" and "Bootstrap's all-plugins-loaded", or at core start without Metamod. The OnTakeDamage hook attach moves with it. The managed event sequence for a scripted map change is identical in Plugin Mode and Proxy Mode.

**Blocked by:** 05

**Status:** resolved (PR #60, merged into `hardening/spec-d` as 8e7e8b10)

**Tier:** 2 add-on · must

**Size / risk:** S–M · med. Needs live validation on map change and hibernation.

- [x] Event-order parity test: same map-change script in both modes produces the same managed event sequence (`eng/e2e/cases/level-lifecycle.sh`: Plugin Mode, Proxy Mode, Proxy Mode under Metamod)
- [x] OnTakeDamage hooks work in Proxy Mode with and without Metamod (`take-damage.sh --gameinfo proxy` and `--gameinfo proxy-metamod`)
- [x] Hibernation enter/leave behaves the same in both modes (same `OnServerHibernationUpdate True/False` positions in all three modes)

## Comments

- 2026-12-03 (agent): Implemented on `spec-d/07-level-lifecycle-parity`, draft PR markus-wa/CounterStrikeSharp#60 (merged #59 early for `AllPluginsLoadedGate`, then `hardening/spec-d` c147af7f and 6aec0d0c; merge commits, no conflicts).
  - Gap: on the own host nothing called `ICore::OnLevelStart/OnLevelEnd`, so `OnMapEnd` never fired in Proxy Mode. `OnMapStart` was already fine (it comes from the core's `StartupServer` hook).
  - Fix, `src/core/own_host.cpp` `LevelEvents` (called by `Core::StartOnOwnHost` right after Start, before the server's Init): `IEngineServiceMgr::RegisterLoopMode` (pre, Slot Binding, gated on `cssharp.server/loop-mode`) → for "game", the factory's `CreateLoopMode` (post) → the loop mode's `LoopInit`/`LoopShutdown` (post) → `OnLevelStart`/`OnLevelEnd`. Hooked once per vtable, filtered on the instance; the hooks go with the core's at Stop.
  - All-plugins-loaded "later of" and the OnTakeDamage attach: #59's gate, reused unchanged. The Bootstrap registers no level listener in Proxy Mode, so level events never come twice under Metamod.
  - Shortcuts (in code): `CreateLoopMode` (2), `LoopInit` (0), `LoopShutdown` (1) hooked at compiled slots like Metamod, no Slot Bindings until one moves. The own host passes no map name to `OnLevelStart` (only traced).
  - e2e: `run.sh --wait-log REGEX`, fixture `managed/CounterStrikeSharp.Tests.LevelLifecycle`, case `level-lifecycle.sh`. Live sequence identical in all three modes: AllPluginsLoaded, MapStart de_dust2, MapEnd, MapStart de_inferno, Hibernation True, Hibernation False, MapEnd, MapStart de_mirage, MapEnd (quit).
  - Verified after the layout A merge: `level-lifecycle.sh` in all three modes, smoke 257/0/4 in plugin, proxy and proxy-metamod, `proxy-mode.sh`, `take-damage.sh` in proxy and proxy-metamod. Doctest 200/0/32 skipped; khook-instance 3/3.
  - Known, not this ticket: Plugin Mode quit sometimes ends with exit 137 (pre-existing).
- 2026-12-04 (review agent): Review + fix round on #60, head 37492a3f (fix c3860d69; merges of #63 and #65, no conflicts). Merged into `hardening/spec-d` as 8e7e8b10.
  - Fixed: a KHook registration failure inside the RegisterLoopMode/CreateLoopMode callbacks was thrown into the engine (a crash at boot). It is now logged like the boot-time failure ("OnMapEnd will not fire").
  - Simplified: dropped the own host's alternation flag. Metamod has no `m_bInLevelInit` (it passes on every LoopInit/LoopShutdown) and `Core::OnLevelEnd` already gates on `m_has_level_initialized`. The hook-once bools became "first instance".
  - Test: dropped the hibernation dedupe. The doubled `True` only came from hibernating mid-load, which the wait for `Host activate: Changelevel` prevents; the filter would have hidden a doubled listener. The fixture also records #65's `OnAllPluginsLoaded` alias.
  - Kept as marked shortcuts: fixed loop-mode slots 0/1/2, like the Proxy's own fixed IAppSystem slots; the empty level-start map name (only a trace; `OnMapStart(mapName)` comes from `Hook_StartupServer` in both modes).
  - Verified on 37492a3f: sniper build, doctest 212/0/32, khook-instance 3/3; `level-lifecycle.sh` unfiltered and byte-identical in all 3 modes; smoke proxy 257/0/4; `proxy-mode.sh` pass; CI green. Not rerun after the merges: smoke plugin/proxy-metamod and `take-damage.sh`.
