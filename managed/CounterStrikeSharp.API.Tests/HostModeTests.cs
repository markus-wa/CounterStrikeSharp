using System.Reflection;
using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Core.Attributes;

namespace CounterStrikeSharp.API.Tests;

// Server.HostMode, Server.IsMetamodLoaded and Utilities.MetaFactory through a fake Host (the core's natives replaced).
// Static state: one collection, so no test sees another's host.
[Collection(nameof(HostModeTests))]
public class HostModeTests : IDisposable
{
    private readonly Func<int> _originalMode = Server.QueryHostMode;
    private readonly Func<bool> _originalMetamodLoaded = Server.QueryMetamodLoaded;
    private readonly Func<string, IntPtr> _originalMetaFactory = Utilities.FindMetaInterface;

    private static readonly IntPtr PluginManager = new(0x1000);

    // The Host as the core's natives report it: its mode, and Metamod's API with the interfaces it exposes, if attached.
    private void FakeHost(HostMode mode, bool metamodLoaded)
    {
        Server.QueryHostMode = () => (int)mode;
        Server.QueryMetamodLoaded = () => metamodLoaded;
        Utilities.FindMetaInterface = name => metamodLoaded && name == "IPluginManager" ? PluginManager : IntPtr.Zero;
    }

    public void Dispose()
    {
        Server.QueryHostMode = _originalMode;
        Server.QueryMetamodLoaded = _originalMetamodLoaded;
        Utilities.FindMetaInterface = _originalMetaFactory;
    }

    [Theory]
    [InlineData(HostMode.Plugin, true)] // Plugin Mode
    [InlineData(HostMode.Proxy, true)] // Proxy Mode under Metamod
    [InlineData(HostMode.Proxy, false)] // Proxy Mode alone, Metamod broken, or after `meta unload` of the Bootstrap
    public void HostModeAndIsMetamodLoadedMirrorTheHost(HostMode mode, bool metamodLoaded)
    {
        FakeHost(mode, metamodLoaded);

        Assert.Equal(mode, Server.HostMode);
        Assert.Equal(metamodLoaded, Server.IsMetamodLoaded);
    }

    [Fact]
    public void HostModeValuesAreTheCoresHostModeValues()
    {
        // core/host.h HostMode: Plugin = 0, Proxy = 1.
        Server.QueryHostMode = () => 0;
        Assert.Equal(HostMode.Plugin, Server.HostMode);
        Server.QueryHostMode = () => 1;
        Assert.Equal(HostMode.Proxy, Server.HostMode);
    }

    [Fact]
    public void MetaFactoryFindsMetamodsInterfacesWhileItsApiIsReachable()
    {
        FakeHost(HostMode.Proxy, metamodLoaded: true);

        Assert.Equal(PluginManager, Utilities.MetaFactory("IPluginManager"));
        Assert.Null(Utilities.MetaFactory("MultiAddonManager003")); // not exposed
    }

    [Fact]
    public void MetaFactoryIsNullWithoutMetamodsApi()
    {
        FakeHost(HostMode.Proxy, metamodLoaded: false);

        Assert.Null(Utilities.MetaFactory("IPluginManager"));
    }

    [Theory]
    [InlineData(typeof(Listeners.OnMetamodAllPluginsLoaded), "OnMetamodAllPluginsLoaded")]
    [InlineData(typeof(Listeners.OnAllPluginsLoaded), "OnAllPluginsLoaded")]
    public void BothAllPluginsLoadedListenersAreTheCoresCallbacks(Type listener, string callback)
    {
        // The core fires both callbacks by these names at the same moment, once per start (core.cpp, AllPluginsLoadedGate).
        Assert.Equal(callback, listener.GetCustomAttribute<ListenerNameAttribute>()?.Name);
        Assert.Empty(listener.GetMethod("Invoke")!.GetParameters());
    }
}
