using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Core.Bindings;
using Microsoft.Extensions.Logging;

namespace CounterStrikeSharp.API.Tests;

// Listeners backed by a disabled Engine Feature register, log once, and never fire (ADR-0002).
public class ListenerEngineFeatureTests
{
    private sealed class CapturingLogger : ILogger
    {
        public List<(LogLevel Level, string Message)> Entries { get; } = new();

        public IDisposable? BeginScope<TState>(TState state) where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception,
            Func<TState, Exception?, string> formatter) => Entries.Add((logLevel, formatter(state, exception)));
    }

    // The native-owned Engine Feature as the native report carries it.
    private static EngineFeatureSet SetWithGameSystemEvents(bool resolved)
    {
        var gameSystemEvents = new EngineFeatureDeclaration("cssharp.server/game-system-events",
            [BindingDeclaration.Signature("IGameSystem_InitAllSystems_pFirst")]);
        var report = new ResolutionReport("1.42.0.1/2000950",
            [
                new BindingResult("IGameSystem_InitAllSystems_pFirst", BindingKind.Signature, resolved,
                    resolved ? BindingFailureReason.None : BindingFailureReason.NotFound, resolved ? 1 : 0, resolved ? 0x1000 : 0, 0,
                    "server")
            ],
            [gameSystemEvents]);
        return new EngineFeatureSet(report, []);
    }

    [Theory]
    [InlineData("OnServerPrecacheResources")]
    [InlineData("OnServerPreEntityThink")]
    [InlineData("OnServerPostEntityThink")]
    [InlineData("OnPlayerButtonsChanged")]
    public void GameSystemListenerOnDisabledGameSystemEventsWarnsOnce(string listenerName)
    {
        var set = SetWithGameSystemEvents(resolved: false);
        var logger = new CapturingLogger();

        Assert.False(ListenerEngineFeatures.CheckRegistration(set, listenerName, logger));
        Assert.False(ListenerEngineFeatures.CheckRegistration(set, listenerName, logger));

        var entry = Assert.Single(logger.Entries);
        Assert.Equal(LogLevel.Warning, entry.Level);
        Assert.Equal(
            $"{listenerName} listener registered on cssharp.server/game-system-events disabled " +
            "(IGameSystem_InitAllSystems_pFirst: not found); it will never fire",
            entry.Message);
    }

    [Fact]
    public void GameSystemListenerOnAvailableGameSystemEventsIsSilent()
    {
        var logger = new CapturingLogger();

        Assert.True(ListenerEngineFeatures.CheckRegistration(SetWithGameSystemEvents(resolved: true), "OnServerPreEntityThink", logger));
        Assert.Empty(logger.Entries);
    }

    [Fact]
    public void ChatListenerOnDisabledSayHooksWarnsOnce()
    {
        var sayHooks = new EngineFeatureDeclaration("cssharp.chat/say-hooks", [BindingDeclaration.Signature("Host_Say")]);
        var report = new ResolutionReport("1.42.0.1/2000950",
            [new BindingResult("Host_Say", BindingKind.Signature, false, BindingFailureReason.NotFound, 0, 0, 0, "server")],
            [sayHooks]);
        var set = new EngineFeatureSet(report, []);
        var logger = new CapturingLogger();

        Assert.False(ListenerEngineFeatures.CheckRegistration(set, "OnPlayerChat", logger));

        var entry = Assert.Single(logger.Entries);
        Assert.Equal(
            "OnPlayerChat listener registered on cssharp.chat/say-hooks disabled (Host_Say: not found); it will never fire",
            entry.Message);
    }

    [Fact]
    public void ListenersOfDifferentPluginsAreEachWarnedOnce()
    {
        var set = SetWithGameSystemEvents(resolved: false);
        var logger = new CapturingLogger();
        object firstPlugin = new(), secondPlugin = new();

        ListenerEngineFeatures.CheckRegistration(set, "OnServerPreEntityThink", logger, firstPlugin);
        ListenerEngineFeatures.CheckRegistration(set, "OnServerPreEntityThink", logger, secondPlugin);
        ListenerEngineFeatures.CheckRegistration(set, "OnServerPreEntityThink", logger, secondPlugin);

        Assert.Equal(2, logger.Entries.Count);
    }

    [Fact]
    public void ListenerNotBackedByAnEngineFeatureIsUnaffected()
    {
        var logger = new CapturingLogger();

        Assert.True(ListenerEngineFeatures.CheckRegistration(SetWithGameSystemEvents(resolved: false), "OnMapEnd", logger));
        Assert.Empty(logger.Entries);
    }

    private static EngineFeatureSet SetWithEntityLookup(bool available)
    {
        BindingResult[] bindings = available
            ?
            [
                new("sizeof(CEntityIdentity)", BindingKind.Layout, true, BindingFailureReason.None, 0, 0, 0x70, "server"),
                new("CEntityIdentity::m_EHandle", BindingKind.Layout, true, BindingFailureReason.None, 0, 0, 0x10, "server"),
                new("CEntityInstance::m_pEntity", BindingKind.SchemaField, true, BindingFailureReason.None, 0, 0, 0x10, "server"),
            ]
            : [new("sizeof(CEntityIdentity)", BindingKind.Layout, false, BindingFailureReason.LayoutMismatch, 0, 0, 0, "server")];
        return new EngineFeatureSet(new ResolutionReport("1.42.0.1/2000950", bindings, []), [ManagedEngineFeatures.EntityLookup]);
    }

    private static bool ListenerNeedsEntityLookup(Type listener) =>
        listener.GetMethod("Invoke")!.GetParameters().Any(p => ListenerEngineFeatures.NeedsEntityLookup(p.ParameterType));

    // Entity parameters (and game events with an entity field) need cssharp.entity/lookup to be built; others don't, also
    // when cast from a primitive (CheckTransmit's info list, OnClientAuthorized's SteamID).
    [Fact]
    public void NeedsEntityLookupOnlyForEntityArguments()
    {
        Assert.True(ListenerNeedsEntityLookup(typeof(Listeners.OnEntityCreated)));
        Assert.True(ListenerNeedsEntityLookup(typeof(Listeners.OnPlayerTakeDamagePre)));
        Assert.True(ListenerNeedsEntityLookup(typeof(Listeners.OnPlayerButtonsChanged)));
        Assert.False(ListenerNeedsEntityLookup(typeof(Listeners.OnTick)));
        Assert.False(ListenerNeedsEntityLookup(typeof(Listeners.OnClientConnect)));
        Assert.False(ListenerNeedsEntityLookup(typeof(Listeners.OnClientAuthorized)));
        Assert.False(ListenerNeedsEntityLookup(typeof(Listeners.CheckTransmit)));

        Assert.True(ListenerEngineFeatures.NeedsEntityLookup(typeof(EventPlayerDeath)));
        Assert.False(ListenerEngineFeatures.NeedsEntityLookup(typeof(EventRoundStart)));
    }

    // While cssharp.entity/lookup is disabled, a listener and a game event handler with entity arguments skip every call
    // and warn once each (per handler kind and plugin); handlers without entity arguments run, silently.
    [Fact]
    public void HandlersWithEntityArgumentsOnDisabledEntityLookupAreSkippedWithOneWarningEach()
    {
        var set = SetWithEntityLookup(available: false);
        var logger = new CapturingLogger();

        for (var call = 0; call < 2; call++)
        {
            Assert.False(ListenerEngineFeatures.CanBuildEntityArguments(set, true, "OnEntityCreated listener", logger));
            Assert.False(ListenerEngineFeatures.CanBuildEntityArguments(set, true, "player_death event handler", logger));
            Assert.True(ListenerEngineFeatures.CanBuildEntityArguments(set, false, "OnTick listener", logger));
            Assert.True(ListenerEngineFeatures.CanBuildEntityArguments(set, false, "round_start event handler", logger));
        }

        Assert.Equal(
            [
                "OnEntityCreated listener registered on cssharp.entity/lookup disabled (sizeof(CEntityIdentity): layout mismatch); it will never fire",
                "player_death event handler registered on cssharp.entity/lookup disabled (sizeof(CEntityIdentity): layout mismatch); it will never fire",
            ],
            logger.Entries.Select(e => e.Message));
        Assert.All(logger.Entries, e => Assert.Equal(LogLevel.Warning, e.Level));
    }

    // A player's command needs its caller looked up: while cssharp.entity/lookup is disabled the handler skips it (warned
    // once) instead of seeing a null caller, which would look console-issued. Console commands always run.
    [Fact]
    public void PlayerCommandOnDisabledEntityLookupIsSkippedWithOneWarning()
    {
        var set = SetWithEntityLookup(available: false);
        var logger = new CapturingLogger();

        Assert.True(ListenerEngineFeatures.CanBuildEntityArguments(set, false, "Command listener on player commands", logger));
        Assert.Empty(logger.Entries);

        Assert.False(ListenerEngineFeatures.CanBuildEntityArguments(set, true, "Command listener on player commands", logger));
        Assert.False(ListenerEngineFeatures.CanBuildEntityArguments(set, true, "Command listener on player commands", logger));

        var entry = Assert.Single(logger.Entries);
        Assert.Equal(LogLevel.Warning, entry.Level);
        Assert.StartsWith("Command listener on player commands registered on cssharp.entity/lookup disabled (sizeof(CEntityIdentity): ",
            entry.Message);
    }

    [Fact]
    public void HandlersWithEntityArgumentsOnAvailableEntityLookupRun()
    {
        var logger = new CapturingLogger();

        Assert.True(ListenerEngineFeatures.CanBuildEntityArguments(SetWithEntityLookup(available: true), true,
            "Command listener on player commands", logger));
        Assert.Empty(logger.Entries);
    }
}
