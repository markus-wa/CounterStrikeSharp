using System;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using CounterStrikeSharp.API;
using CounterStrikeSharp.API.Core;
using CounterStrikeSharp.API.Core.Bindings;
using CounterStrikeSharp.API.Modules.Entities;
using CounterStrikeSharp.API.Modules.Memory;
using Xunit;

namespace NativeTestsPlugin;

// Layouts read from the schema at boot (Layout Checks) on the live server: the values, and the accessors that use them.
public class LayoutTests
{
    // The constants the Layout Bindings replaced, as of 1.42.0.1.
    [Theory]
    [InlineData("sizeof(CEntityIdentity)", 0x70)]
    [InlineData("CEntityIdentity::m_EHandle", 0x10)]
    [InlineData("CPlayerPawnComponent::m_pPawn", 0x38)]
    [InlineData("CBaseEntity::m_nSubclassID.m_pVData", 4)]
    public void SchemaReadLayout_EqualsTheConstantItReplaced(string key, int constant)
    {
        var binding = EngineFeatures.Current.Report.Find(key);
        Assert.NotNull(binding);
        Console.WriteLine($"[LayoutTests] {key}: {(binding!.Resolved ? $"0x{binding.Offset:X}" : binding.Reason)} (constant 0x{constant:X})");
        Assert.Equal(BindingKind.Layout, binding.Kind);
        Assert.True(binding.Resolved);
        Assert.Equal(constant, binding.Offset);
    }

    [Theory]
    [InlineData(EngineFeature.EntityLookup)]
    [InlineData(EngineFeature.PlayerServicesPawn)]
    [InlineData(EngineFeature.EntityVData)]
    public void LayoutEngineFeatures_AreAvailable(EngineFeature feature)
    {
        Assert.True(EngineFeatures.IsAvailable(feature), EngineFeatures.GetStatus(feature).ToString());
    }

    [Fact]
    public async Task EntityLookups_ByIndexAndHandle_FindThePawn()
    {
        var (player, pawn) = await TestUtils.CreateTestPlayerAsync();

        Assert.Equal(pawn.Handle, EntitySystem.GetEntityByIndex(pawn.Index));
        Assert.Equal(pawn.Handle, EntitySystem.GetEntityByHandle(pawn.EntityHandle));
        Assert.Equal(pawn.EntityHandle.Raw, EntitySystem.GetRawHandleFromEntityPointer(pawn.Handle));
        Assert.Equal(pawn.Handle, player.PlayerPawn.Value!.Handle);

        // The natives read through the same layouts (core/entity_lookup.h).
        Assert.Equal(pawn.Handle, NativeAPI.GetEntityFromIndex((int)pawn.Index));
        Assert.Equal(pawn.EntityHandle.Raw, NativeAPI.GetRefFromEntityPointer(pawn.Handle));
        Assert.Equal(pawn.Handle, NativeAPI.GetEntityPointerFromRef(pawn.EntityHandle.Raw));
        Assert.True(NativeAPI.IsRefValidEntity(pawn.EntityHandle.Raw));
        Assert.Equal("player", NativeAPI.GetDesignerName(pawn.Handle));
    }

    // Passes either way: only while cssharp.entity/lookup is disabled (e2e layouts.sh fails its self-test), the entity
    // natives throw, naming it.
    [Fact]
    public void EntityNatives_ThrowOnlyWhileEntityLookupIsDisabled()
    {
        if (EngineFeatures.IsAvailable(EngineFeature.EntityLookup))
        {
            Assert.NotEqual(IntPtr.Zero, NativeAPI.GetEntityFromIndex(0));
            return;
        }

        var exception = Assert.Throws<NativeException>(() => NativeAPI.GetEntityFromIndex(0));
        Assert.StartsWith("Engine Feature cssharp.entity/lookup is disabled (", exception.Message);
        Console.WriteLine($"[LayoutTests] GetEntityFromIndex threw {exception.GetType().Name}: {exception.Message}");
    }

    // The pawn's services point back at the pawn (CPlayerPawnComponent::m_pPawn).
    [Fact]
    public async Task ServicesPawn_RoundTripsToThePawn()
    {
        var (_, pawn) = await TestUtils.CreateTestPlayerAsync();
        CPlayerPawnComponent?[] services =
            [pawn.MovementServices, pawn.WeaponServices, pawn.ItemServices, pawn.CameraServices, pawn.UseServices, pawn.WaterServices];

        Assert.All(services.Where(s => s != null), s => Assert.Equal(pawn.Handle, s!.Pawn.Value.Handle));
    }

    // RTTI probe: a weapon's VData pointer points at an object whose vtable is CCSWeaponBaseVData's.
    [Fact]
    public async Task GetVData_PointsAtAnObjectOfTheVDataClass()
    {
        var (_, pawn) = await TestUtils.CreateTestPlayerAsync();
        var weapon = pawn.WeaponServices!.MyWeapons.Select(w => w.Value).First(w => w != null)!;

        var vdata = weapon.GetVData<CCSWeaponBaseVData>();

        Assert.NotNull(vdata);
        Assert.Equal(NativeAPI.FindVirtualTable(Addresses.ServerPath, "CCSWeaponBaseVData"), Marshal.ReadIntPtr(vdata!.Handle));
        Assert.False(string.IsNullOrEmpty(vdata.Name));
    }
}
