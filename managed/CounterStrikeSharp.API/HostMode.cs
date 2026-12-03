namespace CounterStrikeSharp.API;

/// <summary>
/// How CounterStrikeSharp was loaded, see <see cref="Server.HostMode"/>.
/// </summary>
public enum HostMode
{
    /// <summary>
    /// Loaded by Metamod as a Metamod plugin: the default install.
    /// </summary>
    Plugin = 0,

    /// <summary>
    /// Loaded through CounterStrikeSharp's own Proxy as the game server library, with or without Metamod.
    /// </summary>
    Proxy = 1,
}
