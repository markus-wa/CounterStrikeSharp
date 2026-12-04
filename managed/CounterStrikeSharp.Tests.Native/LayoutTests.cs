using System;
using System.Collections.Generic;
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

    // Native handles lower the serial of an identity flagged EF_IS_INVALID_EHANDLE (as the SDK's GetRefEHandle), managed
    // ones do not. They agree on every live entity, and on each entity the entity listeners see while a bot joins and a
    // prop is created, spawned and removed. Managed keeps ignoring m_flags while this holds.
    [Fact]
    public async Task NativeAndManagedHandles_AgreeOnEveryEntity()
    {
        var report = EngineFeatures.Current.Report;
        var instanceIdentity = (int)report.Find("CEntityInstance::m_pEntity")!.Offset;
        var flagsOffset = (int)report.Find("CEntityIdentity::m_flags")!.Offset;
        var mismatches = new List<string>();
        int seen = 0, flagged = 0;

        void Compare(string when, IntPtr entity)
        {
            if (entity == IntPtr.Zero) return;
            seen++;
            var identity = Marshal.ReadIntPtr(entity, instanceIdentity);
            if (identity != IntPtr.Zero && (Marshal.ReadInt32(identity, flagsOffset) & 1) != 0) flagged++;
            var native = NativeAPI.GetRefFromEntityPointer(entity);
            var managed = EntitySystem.GetRawHandleFromEntityPointer(entity);
            if (native != managed) mismatches.Add($"{when} {NativeAPI.GetDesignerName(entity)}: native 0x{native:X8}, managed 0x{managed:X8}");
        }

        var created = FunctionReference.Create((IntPtr entity) => Compare("created", entity));
        var spawned = FunctionReference.Create((IntPtr entity) => Compare("spawned", entity));
        var deleted = FunctionReference.Create((IntPtr entity) => Compare("deleted", entity));
        try
        {
            NativeAPI.AddListener("OnEntityCreated", created);
            NativeAPI.AddListener("OnEntitySpawned", spawned);
            NativeAPI.AddListener("OnEntityDeleted", deleted);

            await TestUtils.CreateTestPlayerAsync();
            var prop = Utilities.CreateEntityByName<CBaseModelEntity>("prop_dynamic")!;
            prop.DispatchSpawn();
            var seenBeforeRemove = seen;
            prop.Remove();
            // The listeners only fire while cssharp.entity/lifecycle-events is available (e2e entity-lifecycle.sh kills it).
            if (EngineFeatures.IsAvailable(EngineFeature.EntityLifecycleEvents))
                await TestUtils.WaitUntilAsync(() => seen > seenBeforeRemove, "OnEntityDeleted for the removed prop");

            foreach (var entity in Utilities.GetAllEntities())
                Compare("alive", entity.Handle);
        }
        finally
        {
            NativeAPI.RemoveListener("OnEntityCreated", created);
            NativeAPI.RemoveListener("OnEntitySpawned", spawned);
            NativeAPI.RemoveListener("OnEntityDeleted", deleted);
        }

        Console.WriteLine($"[LayoutTests] handles compared: {seen}, identities flagged EF_IS_INVALID_EHANDLE: {flagged}, " +
                          $"mismatches: {mismatches.Count}{string.Concat(mismatches.Take(10).Select(m => "\n  " + m))}");
        Assert.Empty(mismatches);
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

    // Passes either way: listeners and game event handlers whose arguments need an entity lookup run while
    // cssharp.entity/lookup is available and are skipped while it is disabled (e2e layouts.sh checks the one warning per
    // handler kind and that no call logs an error); handlers without entity arguments always run.
    [Fact]
    public void HandlersWithEntityArguments_SkipOnlyWhileEntityLookupIsDisabled()
    {
        var plugin = NativeTestsPlugin.Instance;
        int created = 0, footsteps = 0, messages = 0;
        Listeners.OnEntityCreated onCreated = _ => created++;
        BasePlugin.GameEventHandler<EventPlayerFootstep> onFootstep = (_, _) =>
        {
            footsteps++;
            return HookResult.Continue;
        };
        BasePlugin.GameEventHandler<EventGameMessage> onMessage = (_, _) =>
        {
            messages++;
            return HookResult.Continue;
        };

        plugin.RegisterListener(onCreated);
        plugin.RegisterEventHandler(onFootstep);
        plugin.RegisterEventHandler(onMessage);
        try
        {
            for (var call = 0; call < 2; call++)
            {
                // Raw pointers: building an entity wrapper needs the lookup too.
                var entity = VirtualFunctions.UTIL_CreateEntityByName("info_target", -1);
                NativeAPI.AcceptInput(entity, "Kill", IntPtr.Zero, IntPtr.Zero, "", 0);
                new EventPlayerFootstep(true).FireEvent(true);
                new EventGameMessage(true).FireEvent(true);
            }
        }
        finally
        {
            plugin.RemoveListener(onCreated);
            plugin.DeregisterEventHandler(onFootstep);
            plugin.DeregisterEventHandler(onMessage);
        }

        var available = EngineFeatures.IsAvailable(EngineFeature.EntityLookup);
        Console.WriteLine($"[LayoutTests] entity lookup available: {available}; OnEntityCreated calls: {created}, " +
                          $"player_footstep: {footsteps}, game_message: {messages}");
        if (available)
        {
            // OnEntityCreated also needs cssharp.entity/lifecycle-events (e2e entity-lifecycle.sh kills it).
            if (EngineFeatures.IsAvailable(EngineFeature.EntityLifecycleEvents))
                Assert.True(created >= 2);
            Assert.Equal(2, footsteps);
        }
        else
        {
            Assert.Equal(0, created);
            Assert.Equal(0, footsteps);
        }

        Assert.Equal(2, messages);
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
