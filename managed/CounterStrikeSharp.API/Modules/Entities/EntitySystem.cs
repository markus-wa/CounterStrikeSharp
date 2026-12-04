using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;
using CounterStrikeSharp.API.Core.Bindings;
using CounterStrikeSharp.API.Modules.Utils;

namespace CounterStrikeSharp.API.Modules.Entities;

public static class EntitySystem
{
    private static Lazy<IntPtr> ConcreteEntityListPointer = new(NativeAPI.GetConcreteEntityListPointer, LazyThreadSafetyMode.PublicationOnly);

    /// <summary>
    /// Gets whether the entity system has been initialized.
    /// </summary>
    public static bool IsInitialized => NativeAPI.IsEntitySystemInitialized();

    private const int MaxEntities = 32768;
    private const int MaxEntitiesPerChunk = 512;
    private const int MaxChunks = MaxEntities / MaxEntitiesPerChunk;
    private const uint InvalidEHandleIndex = 0xFFFFFFFF;

    /// <summary>
    /// The entity layouts read from the schema at boot (Layout Checks): the identity size and handle offset, and the
    /// instance's identity pointer.
    /// </summary>
    internal sealed record Layout(int IdentitySize, int HandleOffset, int InstanceIdentity)
    {
        /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.entity/lookup</c> is disabled</exception>
        internal static Layout From(EngineFeatureSet features) => new(
            features.GetOffset(ManagedEngineFeatures.EntityLookup, ManagedEngineFeatures.Layouts.EntityIdentitySize),
            features.GetOffset(ManagedEngineFeatures.EntityLookup, ManagedEngineFeatures.Layouts.EntityIdentityHandle),
            features.GetOffset(ManagedEngineFeatures.EntityLookup, ManagedEngineFeatures.Layouts.EntityInstanceIdentity));
    }

    // Every entity access looks its entity up: read the layout once per Engine Feature set, not per lookup.
    private sealed record CachedLayout(EngineFeatureSet Features, Layout Layout);

    private static CachedLayout? _layout;

    /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.entity/lookup</c> is disabled</exception>
    internal static Layout CurrentLayout
    {
        get
        {
            var features = EngineFeatures.Current;
            var cached = _layout;
            if (cached != null && ReferenceEquals(cached.Features, features)) return cached.Layout;
            var layout = Layout.From(features);
            _layout = new CachedLayout(features, layout);
            return layout;
        }
    }

    static unsafe Span<IntPtr> IdentityChunks => new((void*)ConcreteEntityListPointer.Value, MaxChunks);
    public static IntPtr FirstActiveEntity => Marshal.ReadIntPtr(ConcreteEntityListPointer.Value, MaxEntitiesPerChunk);

    public static IntPtr? GetEntityByHandle(uint raw)
    {
        return GetEntityByHandle(new CHandle<CEntityInstance>(raw));
    }

    /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.entity/lookup</c> is disabled</exception>
    public static IntPtr? GetEntityByHandle<T>(CHandle<T> handle) where T : NativeEntity
    {
        if (!handle.IsValid)
            return null;

        var layout = CurrentLayout;
        return GetEntityByHandle(IdentityChunks, handle.Raw, layout);
    }

    internal static IntPtr? GetEntityByHandle(ReadOnlySpan<IntPtr> identityChunks, uint raw, Layout layout)
    {
        var handle = new CEntityHandle(raw);
        IntPtr pChunkToUse = identityChunks[(int)(handle.Index / MaxEntitiesPerChunk)];
        if (pChunkToUse == IntPtr.Zero)
            return null;

        IntPtr pIdentityPtr = IntPtr.Add(pChunkToUse, layout.IdentitySize * (int)(handle.Index % MaxEntitiesPerChunk));

        if (pIdentityPtr == IntPtr.Zero)
            return null;

        var foundHandle = new CEntityHandle(pIdentityPtr + layout.HandleOffset);

        if (foundHandle.Raw != handle.Raw)
            return null;

        return Marshal.ReadIntPtr(pIdentityPtr);
    }

    /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.entity/lookup</c> is disabled</exception>
    public static IntPtr? GetEntityByIndex(uint index)
    {
        if ((int)index <= -1 || index >= MaxEntities - 1) return null;

        var layout = CurrentLayout;
        return GetEntityByIndex(IdentityChunks, index, layout);
    }

    internal static IntPtr? GetEntityByIndex(ReadOnlySpan<IntPtr> identityChunks, uint index, Layout layout)
    {
        IntPtr pChunkToUse = identityChunks[(int)(index / MaxEntitiesPerChunk)];
        if (pChunkToUse == IntPtr.Zero)
            return null;

        IntPtr pIdentityPtr = IntPtr.Add(pChunkToUse, layout.IdentitySize * (int)(index % MaxEntitiesPerChunk));

        if (pIdentityPtr == IntPtr.Zero)
            return null;

        var foundHandle = new CEntityHandle(pIdentityPtr + layout.HandleOffset);

        if (foundHandle.Index != index)
            return null;

        return Marshal.ReadIntPtr(pIdentityPtr);
    }

    /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.entity/lookup</c> is disabled</exception>
    public static uint GetRawHandleFromEntityPointer(IntPtr pointer)
    {
        if (pointer == IntPtr.Zero)
            return InvalidEHandleIndex;

        return GetRawHandleFromEntityPointer(pointer, CurrentLayout);
    }

    internal static uint GetRawHandleFromEntityPointer(IntPtr pointer, Layout layout)
    {
        var identity = Marshal.ReadIntPtr(pointer, layout.InstanceIdentity);
        return identity == IntPtr.Zero ? InvalidEHandleIndex : new CEntityHandle(identity + layout.HandleOffset).Raw;
    }

}
