using CounterStrikeSharp.API;
using CounterStrikeSharp.API.Core;
using Microsoft.Extensions.Logging;

namespace MetaFactoryTestPlugin;

/// <summary>
/// End-to-end fixture for the Host as plugins see it (eng/e2e/cases/proxy-mode.sh): logs <see cref="Server.HostMode"/>,
/// <see cref="Server.IsMetamodLoaded"/> and what <see cref="Utilities.MetaFactory"/> finds for Metamod's own interface
/// and MultiAddonManager's, at plugin load and on <c>css_metafactory_probe</c> (e.g. after <c>meta unload</c> of the
/// Bootstrap), and each firing of both all-plugins-loaded listeners.
/// </summary>
public class MetaFactoryTestPlugin : BasePlugin
{
    public override string ModuleName => "MetaFactory Test";
    public override string ModuleVersion => "v1.0.0";

    public override void Load(bool hotReload)
    {
        Probe("load");
        RegisterListener<Listeners.OnMetamodAllPluginsLoaded>(() => Logger.LogInformation("MetaFactoryTest: OnMetamodAllPluginsLoaded"));
        RegisterListener<Listeners.OnAllPluginsLoaded>(() => Logger.LogInformation("MetaFactoryTest: OnAllPluginsLoaded"));
        AddCommand("css_metafactory_probe", "Logs what MetaFactory finds", (_, _) => Probe("command"));
    }

    private void Probe(string when)
    {
        Logger.LogInformation("MetaFactoryTest ({When}): HostMode {Mode}, IsMetamodLoaded {Loaded}", when, Server.HostMode,
            Server.IsMetamodLoaded);
        foreach (var name in new[] { "IPluginManager", "MultiAddonManager003" })
            Logger.LogInformation("MetaFactoryTest ({When}): {Name} {Result}", when, name,
                Utilities.MetaFactory(name) is null ? "null" : "found");
    }
}
