using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Core.Bindings;
using Microsoft.Extensions.Logging;

namespace CounterStrikeSharp.API.Tests;

// The entity listeners fire through cssharp.entity/lifecycle-events (CGameEntitySystem_AddListenerEntity,
// CGameEntitySystem_RemoveListenerEntity): a Kill Switch on either leaves them registered but silent.
[Collection(nameof(EngineFeaturesApiTests))]
public class EntityLifecycleEngineFeatureTests : IDisposable
{
    private const string LifecycleEvents = "cssharp.entity/lifecycle-events";

    private sealed class CapturingLogger : ILogger
    {
        public List<(LogLevel Level, string Message)> Entries { get; } = new();

        public IDisposable? BeginScope<TState>(TState state) where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(LogLevel logLevel, EventId eventId, TState state, Exception? exception,
            Func<TState, Exception?, string> formatter) => Entries.Add((logLevel, formatter(state, exception)));
    }

    private static readonly EngineFeatureDeclaration NativeLifecycleEvents = new(LifecycleEvents,
        [BindingDeclaration.Signature("CGameEntitySystem_AddListenerEntity"), BindingDeclaration.Signature("CGameEntitySystem_RemoveListenerEntity")]);

    private static BindingResult Signature(string key, bool resolved, BindingFailureReason reason = BindingFailureReason.None) =>
        new(key, BindingKind.Signature, resolved, reason, resolved ? 1 : 0, resolved ? 0x1000 : 0, 0, "server");

    private static EngineFeatureSet Features(bool addResolved) =>
        new(new ResolutionReport("1.42.0.1/2000950",
                [
                    Signature("CGameEntitySystem_AddListenerEntity", addResolved,
                        addResolved ? BindingFailureReason.None : BindingFailureReason.DisabledByGamedata),
                    Signature("CGameEntitySystem_RemoveListenerEntity", true),
                ],
                [NativeLifecycleEvents]),
            ManagedEngineFeatures.All);

    public void Dispose() => EngineFeatures.Reset();

    [Theory]
    [InlineData("OnEntityCreated")]
    [InlineData("OnEntitySpawned")]
    [InlineData("OnEntityDeleted")]
    [InlineData("OnEntityParentChanged")]
    public void EntityListenersOnAKilledListenerBindingRegisterButWarnOnce(string listener)
    {
        var features = Features(addResolved: false);
        var logger = new CapturingLogger();

        Assert.False(ListenerEngineFeatures.CheckRegistration(features, listener, logger));
        Assert.False(ListenerEngineFeatures.CheckRegistration(features, listener, logger));

        var entry = Assert.Single(logger.Entries);
        Assert.Equal(LogLevel.Warning, entry.Level);
        Assert.Equal($"{listener} listener registered on {LifecycleEvents} disabled " +
                     "(CGameEntitySystem_AddListenerEntity: disabled by gamedata); it will never fire", entry.Message);
    }

    [Fact]
    public void EntityListenersRegisterSilentlyWhenBothListenerBindingsResolved()
    {
        var logger = new CapturingLogger();

        Assert.True(ListenerEngineFeatures.CheckRegistration(Features(addResolved: true), "OnEntityCreated", logger));
        Assert.Empty(logger.Entries);
    }
}
