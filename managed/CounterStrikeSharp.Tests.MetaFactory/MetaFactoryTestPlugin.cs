using CounterStrikeSharp.API;
using CounterStrikeSharp.API.Core;
using Microsoft.Extensions.Logging;

namespace MetaFactoryTestPlugin;

/// <summary>
/// End-to-end fixture for Metamod's API in Proxy Mode (eng/e2e/cases/proxy-mode.sh): logs what
/// <see cref="Utilities.MetaFactory"/> finds for Metamod's own interface and MultiAddonManager's, at plugin load and on
/// <c>css_metafactory_probe</c> (e.g. after <c>meta unload</c> of the Bootstrap), and every all-plugins-loaded.
/// </summary>
public class MetaFactoryTestPlugin : BasePlugin
{
    public override string ModuleName => "MetaFactory Test";
    public override string ModuleVersion => "v1.0.0";

    public override void Load(bool hotReload)
    {
        Probe("load");
        RegisterListener<Listeners.OnMetamodAllPluginsLoaded>(() => Logger.LogInformation("MetaFactoryTest: all plugins loaded"));
        AddCommand("css_metafactory_probe", "Logs what MetaFactory finds", (_, _) => Probe("command"));
    }

    private void Probe(string when)
    {
        foreach (var name in new[] { "IPluginManager", "MultiAddonManager003" })
            Logger.LogInformation("MetaFactoryTest ({When}): {Name} {Result}", when, name,
                Utilities.MetaFactory(name) is null ? "null" : "found");
    }
}
