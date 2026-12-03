using System;
using CounterStrikeSharp.API.Core;

namespace LevelLifecycleTestPlugin;

/// <summary>
/// End-to-end fixture for level lifecycle parity (Plugin Mode and Proxy Mode): prints one <c>[LevelLifecycle]</c> line per
/// level event a plugin sees, so eng/e2e/cases/level-lifecycle.sh can compare the sequence of both modes.
/// </summary>
public class LevelLifecycleTestPlugin : BasePlugin
{
    public override string ModuleName => "Level Lifecycle Test";
    public override string ModuleVersion => "v1.0.0";

    public override void Load(bool hotReload)
    {
        RegisterListener<Listeners.OnMetamodAllPluginsLoaded>(() => Record("OnMetamodAllPluginsLoaded"));
        RegisterListener<Listeners.OnAllPluginsLoaded>(() => Record("OnAllPluginsLoaded"));
        RegisterListener<Listeners.OnMapStart>(mapName => Record($"OnMapStart {mapName}"));
        RegisterListener<Listeners.OnMapEnd>(() => Record("OnMapEnd"));
        RegisterListener<Listeners.OnServerHibernationUpdate>(hibernating => Record($"OnServerHibernationUpdate {hibernating}"));
    }

    private static void Record(string levelEvent) => Console.WriteLine($"[LevelLifecycle] {levelEvent}");
}
