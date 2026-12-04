using CounterStrikeSharp.API.Modules.Events;
using Microsoft.Extensions.Logging;

namespace CounterStrikeSharp.API.Core.Bindings;

/// <summary>
/// Which Engine Feature fires each listener (by <see cref="Attributes.ListenerNameAttribute"/> name). A listener on a disabled
/// Engine Feature still registers but never fires, so registering it logs once (ADR-0002). Listeners not listed here
/// are not backed by an Engine Feature.
/// </summary>
internal static class ListenerEngineFeatures
{
    private static readonly Dictionary<string, string> Features = new()
    {
        // Chat (Host_Say)
        ["OnPlayerChat"] = EngineFeatureNames.ChatSayHooks,
        // Server lifecycle (GameFrame)
        ["OnTick"] = EngineFeatureNames.ServerGameFrame,
        ["OnGamedataUpdateAvailable"] = EngineFeatureNames.ServerGameFrame, // raised from the game frame task queue
        // Server lifecycle (the other ISource2Server hooks)
        ["OnServerHibernationUpdate"] = EngineFeatureNames.ServerHibernationEvents,
        ["OnGameServerSteamAPIActivated"] = EngineFeatureNames.ServerSteamApiEvents,
        ["OnGameServerSteamAPIDeactivated"] = EngineFeatureNames.ServerSteamApiEvents,
        ["OnHostNameChanged"] = EngineFeatureNames.ServerHostnameChanged,
        ["OnPreFatalShutdown"] = EngineFeatureNames.ServerFatalShutdown,
        ["OnUpdateWhenNotInGame"] = EngineFeatureNames.ServerUpdateWhenNotInGame,
        ["OnServerPreWorldUpdate"] = EngineFeatureNames.ServerPreWorldUpdate,
        // Players and UI (IServerGameClients hooks). A player is authorized only once its connection was seen.
        ["OnClientConnect"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientConnected"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientPutInServer"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientDisconnect"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientDisconnectPost"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientAuthorized"] = EngineFeatureNames.PlayerConnectionEvents,
        ["OnClientVoice"] = EngineFeatureNames.PlayerVoiceEvents,
        ["OnCustomHudClicked"] = EngineFeatureNames.UiCustomHudLayout,
        // Networking
        ["CheckTransmit"] = EngineFeatureNames.NetworkCheckTransmit,
        // Fired from our game system (precache, entity think) and player think (button changes)
        ["OnServerPrecacheResources"] = EngineFeatureNames.ServerGameSystemEvents,
        ["OnServerPreEntityThink"] = EngineFeatureNames.ServerGameSystemEvents,
        ["OnServerPostEntityThink"] = EngineFeatureNames.ServerGameSystemEvents,
        ["OnPlayerButtonsChanged"] = EngineFeatureNames.ServerGameSystemEvents,
        // Entity listeners (added to the engine's listener vector at map start)
        ["OnEntityCreated"] = EngineFeatureNames.EntityLifecycleEvents,
        ["OnEntitySpawned"] = EngineFeatureNames.EntityLifecycleEvents,
        ["OnEntityDeleted"] = EngineFeatureNames.EntityLifecycleEvents,
        ["OnEntityParentChanged"] = EngineFeatureNames.EntityLifecycleEvents,
        // Take damage
        ["OnEntityTakeDamagePre"] = EngineFeatureNames.EntityTakeDamageHooks,
        ["OnEntityTakeDamagePost"] = EngineFeatureNames.EntityTakeDamageHooks,
        ["OnPlayerTakeDamagePre"] = EngineFeatureNames.EntityTakeDamageHooks,
        ["OnPlayerTakeDamagePost"] = EngineFeatureNames.EntityTakeDamageHooks,
        // ConVars (ICvar global change callback)
        ["OnConVarChanged"] = EngineFeatureNames.ConvarsChangeEvents,
        // Never-moved interfaces (StartupServer)
        ["OnMapStart"] = EngineFeatureNames.ServerStartup,
    };

    // Listeners that also need further Engine Features. OnClientAuthorized fires from the IVEngineServer2 auth check, which
    // runs on every game frame.
    private static readonly Dictionary<string, string[]> AlsoNeeded = new()
    {
        ["OnClientAuthorized"] = [EngineFeatureNames.PlayerAuthorization, EngineFeatureNames.ServerGameFrame],
    };

    /// <summary>
    /// True if the listener can fire. Otherwise logs once per listener and registrant that it is registered on a
    /// disabled Engine Feature and returns false; the caller keeps the registration either way.
    /// </summary>
    public static bool CheckRegistration(EngineFeatureSet features, string listenerName, ILogger logger,
        object? registrant = null)
    {
        var canFire = !Features.TryGetValue(listenerName, out var feature) ||
                      features.CheckRegistration(feature, $"{listenerName} listener", logger, registrant);
        if (AlsoNeeded.TryGetValue(listenerName, out var others))
            foreach (var other in others)
                canFire &= features.CheckRegistration(other, $"{listenerName} listener", logger, registrant);
        return canFire;
    }

    /// <summary>
    /// Command listeners (<see cref="BasePlugin.AddCommandListener"/>) see commands from two hooks: a player's typed
    /// commands through IServerGameClients ClientCommand (<c>cssharp.player/client-commands</c>) and console-issued
    /// commands through ICvar DispatchConCommand (<c>cssharp.commands/console-dispatch</c>). They always register; for
    /// each of the two Engine Features that is disabled this logs once that those commands never reach the listener,
    /// and returns false if either is disabled.
    /// </summary>
    public static bool CheckCommandListenerRegistration(EngineFeatureSet features, ILogger logger, object? registrant = null)
    {
        var clientTyped = features.CheckRegistration(EngineFeatureNames.PlayerClientCommands,
            "Command listener on client-typed commands", logger, registrant);
        var consoleIssued = features.CheckRegistration(EngineFeatureNames.CommandsConsoleDispatch,
            "Command listener on console-issued commands", logger, registrant);
        return clientTyped && consoleIssued;
    }

    /// <summary>
    /// True if building a handler argument of <paramref name="type"/> looks up an entity through
    /// <c>cssharp.entity/lookup</c>: an entity itself, or a game event with an entity field (its getters build them).
    /// </summary>
    public static bool NeedsEntityLookup(Type type) =>
        typeof(NativeEntity).IsAssignableFrom(type) ||
        (typeof(GameEvent).IsAssignableFrom(type) && type.GetProperties().Any(p => typeof(NativeEntity).IsAssignableFrom(p.PropertyType)));

    /// <summary>
    /// A handler (<paramref name="what"/>) whose arguments need an entity lookup (a listener's entity parameter, a game
    /// event's entity field, a player command's caller) can't get them while <c>cssharp.entity/lookup</c> is disabled, and
    /// null in place of an entity would mislead it (a null command caller looks console-issued: no permission checks).
    /// So the handler skips the call: logs once per handler kind and registrant and returns false. Handlers that need no
    /// entity lookup always run.
    /// </summary>
    public static bool CanBuildEntityArguments(EngineFeatureSet features, bool needsEntityLookup, string what, ILogger logger,
        object? registrant = null) =>
        !needsEntityLookup || features.CheckRegistration(EngineFeatureNames.EntityLookup, what, logger, registrant);
}
