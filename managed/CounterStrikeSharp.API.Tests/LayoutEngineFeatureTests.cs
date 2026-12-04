using System.Runtime.InteropServices;
using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Core.Bindings;
using CounterStrikeSharp.API.Modules.Entities;

namespace CounterStrikeSharp.API.Tests;

// Layouts read from the schema (Layout Checks): entity lookups, *Services.Pawn and GetVData use the values native derived
// at boot, and a layout that could not be derived disables only its Engine Feature, with LayoutMismatch as the reason.
[Collection(nameof(EngineFeaturesApiTests))]
public class LayoutEngineFeatureTests : IDisposable
{
    public void Dispose() => EngineFeatures.Reset();

    private static BindingResult Layout(string key, long value) =>
        new(key, BindingKind.Layout, true, BindingFailureReason.None, 0, 0, value, "server");

    private static BindingResult Field(string key, long value) =>
        new(key, BindingKind.SchemaField, true, BindingFailureReason.None, 0, 0, value, "server");

    private static BindingResult Mismatch(string key) =>
        new(key, BindingKind.Layout, false, BindingFailureReason.LayoutMismatch, 0, 0, 0, "server");

    // Values a future build could have, none equal to today's (0x70, 0x10, 0x10, 0x38, 4).
    private static readonly BindingResult[] MovedLayouts =
    [
        Layout("sizeof(CEntityIdentity)", 0x78),
        Layout("CEntityIdentity::m_EHandle", 0x18),
        Field("CEntityInstance::m_pEntity", 0x20),
        Layout("CPlayerPawnComponent::m_pPawn", 0x40),
        Layout("CBaseEntity::m_nSubclassID.m_pVData", 8),
    ];

    private static void Install(params BindingResult[] bindings) =>
        EngineFeatures.Current = new EngineFeatureSet(new ResolutionReport("1.42.0.1/2000950", bindings, []), ManagedEngineFeatures.All);

    [Fact]
    public void EntityLookupsByIndexAndHandleUseTheDerivedIdentitySizeAndHandleOffset()
    {
        Install(MovedLayouts);
        var layout = EntitySystem.CurrentLayout;
        Assert.Equal(new EntitySystem.Layout(0x78, 0x18, 0x20), layout);

        // One chunk of 512 identities, 0x78 bytes each; entity 3's identity holds its instance and its handle (serial 5).
        const uint index = 3, raw = (5u << 15) | index;
        var chunk = Marshal.AllocHGlobal(512 * 0x78);
        var instance = Marshal.AllocHGlobal(0x30);
        try
        {
            var identity = chunk + (int)index * 0x78;
            Marshal.WriteIntPtr(identity, instance);
            Marshal.WriteInt32(identity + 0x18, (int)raw);
            Marshal.WriteIntPtr(instance + 0x20, identity);
            var chunks = new IntPtr[64];
            chunks[0] = chunk;

            Assert.Equal(instance, EntitySystem.GetEntityByIndex(chunks, index, layout));
            Assert.Equal(instance, EntitySystem.GetEntityByHandle(chunks, raw, layout));
            Assert.Null(EntitySystem.GetEntityByHandle(chunks, (6u << 15) | index, layout));
            Assert.Equal(raw, EntitySystem.GetRawHandleFromEntityPointer(instance, layout));
            Assert.Equal(raw, new CEntityIdentity(identity).EntityHandle.Raw);
        }
        finally
        {
            Marshal.FreeHGlobal(chunk);
            Marshal.FreeHGlobal(instance);
        }
    }

    [Fact]
    public void ServicesPawnReadsTheDerivedPawnOffset()
    {
        Install(MovedLayouts);
        var component = Marshal.AllocHGlobal(0x48);
        try
        {
            Assert.Equal(component + 0x40, new CPlayerPawnComponent(component).Pawn.Handle);
        }
        finally
        {
            Marshal.FreeHGlobal(component);
        }
    }

    [Fact]
    public void GetVDataReadsTheDerivedVDataOffset()
    {
        Install(MovedLayouts);

        Assert.Equal(8, CBaseEntity.VDataOffset(EngineFeatures.Current));
    }

    [Fact]
    public void ALayoutMismatchDisablesOnlyItsEngineFeatureAndIsItsReason()
    {
        Install([.. MovedLayouts.Where(b => b.Key != "CBaseEntity::m_nSubclassID.m_pVData"), Mismatch("CBaseEntity::m_nSubclassID.m_pVData")]);

        var status = EngineFeatures.GetStatus(EngineFeature.EntityVData);
        Assert.False(status.IsAvailable);
        Assert.Equal("CBaseEntity::m_nSubclassID.m_pVData", status.FailedBinding);
        Assert.Equal(BindingFailureReason.LayoutMismatch, status.Reason);
        Assert.True(EngineFeatures.IsAvailable(EngineFeature.EntityLookup));
        Assert.True(EngineFeatures.IsAvailable(EngineFeature.PlayerServicesPawn));

        var exception = Assert.Throws<EngineFeatureUnavailableException>(() =>
            new CBaseEntity(IntPtr.Zero).GetVData<CEntitySubclassVDataBase>());
        Assert.Equal("Engine Feature cssharp.entity/vdata is disabled (CBaseEntity::m_nSubclassID.m_pVData: layout mismatch)",
            exception.Message);
        Assert.Equal(BindingFailureReason.LayoutMismatch, exception.Reason);
    }

    [Fact]
    public void ADisabledEntityLookupOrServicesPawnThrowsTheTypedException()
    {
        Install(Mismatch("sizeof(CEntityIdentity)"), Layout("CEntityIdentity::m_EHandle", 0x10),
            Field("CEntityInstance::m_pEntity", 0x10), Mismatch("CPlayerPawnComponent::m_pPawn"));

        var lookup = Assert.Throws<EngineFeatureUnavailableException>(() => EntitySystem.GetEntityByIndex(1));
        Assert.Equal("cssharp.entity/lookup", lookup.EngineFeature);
        Assert.Equal(BindingFailureReason.LayoutMismatch, lookup.Reason);
        // An invalid handle needs no lookup.
        Assert.Null(EntitySystem.GetEntityByHandle(uint.MaxValue));

        var pawn = Assert.Throws<EngineFeatureUnavailableException>(() => new CPlayerPawnComponent(IntPtr.Zero).Pawn);
        Assert.Equal("cssharp.player/services-pawn", pawn.EngineFeature);
        Assert.Equal(BindingFailureReason.LayoutMismatch, pawn.Reason);
    }

    [Fact]
    public void ThePendingAndNotSelfTestedLayoutsAreReadFromTheReportAndNamedInTheStartupReport()
    {
        // Shape written by bindings::ResolutionReportToJson (src/core/binding_resolver.h).
        const string json = """
            {"buildId":"1.42.0.1/2000950",
             "bindings":[
               {"key":"CPlayerPawnComponent::m_pPawn","kind":"Layout","resolved":true,"status":"Pending","reason":"None",
                "matchCount":0,"address":0,"offset":56,"library":"server"},
               {"key":"ConVarData","kind":"Layout","resolved":true,"status":"Unverified","reason":"None",
                "matchCount":0,"address":0,"offset":0,"library":"tier0"},
               {"key":"CBaseEntity::m_nSubclassID.m_pVData","kind":"Layout","resolved":true,"status":"Resolved","reason":"None",
                "matchCount":0,"address":0,"offset":4,"library":"server"}],
             "features":[]}
            """;

        var report = ResolutionReport.FromJson(json);
        Assert.True(report.Find("CPlayerPawnComponent::m_pPawn") is { Pending: true, Resolved: true, Unverified: false });
        Assert.True(report.Find("ConVarData") is { Unverified: true, Pending: false });
        Assert.True(report.Find("CBaseEntity::m_nSubclassID.m_pVData") is { Pending: false, Unverified: false });

        // Pending is usable: the Engine Feature stays available until the self-test says otherwise.
        var features = new EngineFeatureSet(report, ManagedEngineFeatures.All);
        Assert.True(features.IsAvailable(ManagedEngineFeatures.PlayerServicesPawn.Name));
        var startup = features.FormatStartupReport();
        Assert.Contains("\n  1 Layout Binding(s) not self-tested (see the Layout self-test log lines): ConVarData", startup);
        Assert.Contains("\n  1 Layout Binding(s) pending their self-test, which runs once the game does: CPlayerPawnComponent::m_pPawn", startup);
        Assert.DoesNotContain("Slot Binding(s) unverified", startup);
    }

    [Fact]
    public void ANewReportReplacesTheCachedEntityLayout()
    {
        Install(MovedLayouts);
        Assert.Equal(0x78, EntitySystem.CurrentLayout.IdentitySize);

        Install(Layout("sizeof(CEntityIdentity)", 0x70), Layout("CEntityIdentity::m_EHandle", 0x10),
            Field("CEntityInstance::m_pEntity", 0x10));
        Assert.Equal(new EntitySystem.Layout(0x70, 0x10, 0x10), EntitySystem.CurrentLayout);
    }
}
