---
title: Plugin Mode and Proxy Mode
description: How CounterStrikeSharp can be loaded, how a plugin detects it, and what differs for plugins.
---

# Plugin Mode and Proxy Mode

CounterStrikeSharp can be loaded in two ways. The server operator picks one; plugins run unchanged in both.

- **Plugin Mode** (the default): Metamod loads CounterStrikeSharp as a Metamod plugin. This is how CounterStrikeSharp has always loaded.
- **Proxy Mode** (opt-in, Linux only for now): the operator adds `Game csgo/addons/counterstrikesharp/proxy` to `gameinfo.gi`, below the Metamod line if Metamod is installed. CounterStrikeSharp's own Proxy then loads the game server and CounterStrikeSharp, with or without Metamod. If Metamod is installed, its plugins load as usual, and a Metamod core that fails to load no longer takes CounterStrikeSharp down.

## Detecting the mode

`Server.HostMode` tells how CounterStrikeSharp was actually loaded, which is not always the mode set up in `gameinfo.gi`. `Server.IsMetamodLoaded` tells whether Metamod's API is reachable, so that `Utilities.MetaFactory` can find interfaces of Metamod and its plugins. It does not tell whether Metamod is running: after `meta unload` of CounterStrikeSharp in Proxy Mode, Metamod and its other plugins run on, but `Server.IsMetamodLoaded` is `false`.

| Setup | `Server.HostMode` | `Server.IsMetamodLoaded` |
| --- | --- | --- |
| Plugin Mode | `HostMode.Plugin` | `true` |
| Proxy Mode under Metamod | `HostMode.Proxy` | `true` |
| Proxy Mode without Metamod, or Metamod failed to load | `HostMode.Proxy` | `false` |
| Proxy Mode after `meta unload` of CounterStrikeSharp | `HostMode.Proxy` | `false` (`true` again after `meta load`) |
| Proxy set up under Metamod, but it cannot load the game server (falls back to Plugin Mode) | `HostMode.Plugin` | `true` |

```csharp
public override void Load(bool hotReload)
{
    Logger.LogInformation("Loaded in {Mode} Mode, Metamod {Metamod}", Server.HostMode,
        Server.IsMetamodLoaded ? "loaded" : "not loaded");
}
```

`Server.HostMode` does not change while the server runs. `Server.IsMetamodLoaded` can, so query it where you use Metamod, not once at load.

## `MetaFactory` returns null without Metamod

`Utilities.MetaFactory` returns `null` when the interface is not found, and always while `Server.IsMetamodLoaded` is `false`. A plugin that uses an interface of Metamod or of a Metamod plugin (for example MultiAddonManager's) should handle `null` and degrade gracefully instead of failing to load:

```csharp
var multiAddonManager = Utilities.MetaFactory("MultiAddonManager003");
if (multiAddonManager is null)
{
    Logger.LogWarning("MultiAddonManager is not available (Metamod loaded: {Loaded}), addon features are disabled",
        Server.IsMetamodLoaded);
    return;
}
```

In Proxy Mode under Metamod, Metamod's plugins load before CounterStrikeSharp starts, so `MetaFactory` finds their interfaces already in your plugin's `Load`, as in Plugin Mode.

## All plugins loaded

`Listeners.OnMetamodAllPluginsLoaded` fires in both modes, also without Metamod: once per CounterStrikeSharp start, when the game server has initialized and, if Metamod is loaded, all Metamod plugins have loaded. `Listeners.OnAllPluginsLoaded` fires at the same moment; it is the same event under a name that does not depend on Metamod. Existing plugins that use `OnMetamodAllPluginsLoaded` need no change.

```csharp
RegisterListener<Listeners.OnAllPluginsLoaded>(() => Logger.LogInformation("Server and Metamod plugins are loaded"));
```

Register it in `Load`: a plugin loaded after it fired (hot reload, `css_plugins load`) does not get it. It is not the same as `BasePlugin.OnAllPluginsLoaded(bool hotReload)`, which is called when all CounterStrikeSharp plugins have loaded.

## Hook order next to Metamod plugins

This matters only when a CounterStrikeSharp plugin and a Metamod plugin (such as CS2Fixes) hook the same game function.

- **Plugin Mode:** unchanged. CounterStrikeSharp hooks through Metamod like any Metamod plugin: all hooks on a function share one chain, ordered by Metamod's hook library. A pre-hook that blocks the call (`HookResult.Handled` or `HookResult.Stop`) skips only the game's function: the Metamod plugins' hooks on that function still run. Don't rely on running before or after a given Metamod plugin; with a test plugin that has both pre- and post-hooks, its hooks ran outside CounterStrikeSharp's.
- **Proxy Mode:** CounterStrikeSharp hooks through its own hooking instance, which wraps whatever is already hooked when it hooks. Metamod plugins loaded at server start add the hooks of their `Load` before CounterStrikeSharp starts, so on those functions CounterStrikeSharp's hooks are the outer ones: your pre-hooks run before the Metamod plugins' hooks on that function, and your post-hooks after them. A pre-hook that blocks the call also keeps the Metamod plugins' hooks on that function from running: to them, the call never happened.
- **Proxy Mode, Metamod hooks added later** (a Metamod plugin `meta load`ed after start, or one that adds a hook after loading): on a function that neither Metamod nor a Metamod plugin hooked before CounterStrikeSharp started, the new hooks are the outer ones (their pre-hooks before yours, their post-hooks after yours). On a function Metamod's side already hooked by then, such as `IServerGameClients::ClientCommand` (hooked by Metamod itself for its `meta` client command), CounterStrikeSharp's hooks stay outer.

The end-to-end case `eng/e2e/cases/coexistence.sh` checks this order with a test Metamod plugin on `GameFrame` and `ClientCommand`.

## No unload of CounterStrikeSharp

CounterStrikeSharp runs for the life of the server process in both modes: the engine keeps calling it until the server shuts down, and .NET cannot start a second time in the same process. To restart CounterStrikeSharp itself, restart the server.

- **Plugin Mode:** `meta unload` of CounterStrikeSharp is refused (`Unload failed: CounterStrikeSharp cannot be unloaded while the server runs; restart the server instead`), and everything keeps running. Do not use `meta force_unload` on it: Metamod then removes all of CounterStrikeSharp's hooks, so ticks, timers, commands and events stop until the server restarts, and a later `meta load` of it fails because it already runs.
- **Proxy Mode:** the Proxy runs CounterStrikeSharp. `meta unload` of CounterStrikeSharp only withdraws Metamod's API: CounterStrikeSharp and its plugins keep running, `Server.IsMetamodLoaded` becomes `false` and `MetaFactory` returns `null` until `meta load` hands the API over again (without firing all-plugins-loaded again).

Loading, unloading and hot-reloading CounterStrikeSharp plugins (`css_plugins`) works as usual in both modes.
