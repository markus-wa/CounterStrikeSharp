#include "core/entity_layout.h"

#include <cstring>

#include "core/engine_features.h"
#include "core/layouts.h"

namespace counterstrikesharp::bindings {
namespace {

constexpr std::uint32_t kIsInvalidEHandleFlag = 0x1; // EF_IS_INVALID_EHANDLE
constexpr int kHandleSerialShift = 15;
constexpr std::uint32_t kHandleSerialMask = 0x1FFFF;

template <typename T> T Read(const void* base, std::int64_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const std::byte*>(base) + offset, sizeof(T));
    return value;
}

std::int64_t OffsetOf(const ResolutionReport& report, std::string_view key) { return report.Find(key)->offset; }

const std::byte* IdentityAt(const void* const* identityChunks, int index, const EntityLayout& layout)
{
    const auto* chunk = static_cast<const std::byte*>(identityChunks[index / kIdentitiesPerChunk]);
    return chunk == nullptr ? nullptr : chunk + static_cast<std::int64_t>(index % kIdentitiesPerChunk) * layout.identitySize;
}

std::uint32_t HandleOfIdentity(const std::byte* identity, const EntityLayout& layout)
{
    const auto handle = Read<std::uint32_t>(identity, layout.handleOffset);
    const auto serial =
        ((handle >> kHandleSerialShift) - (Read<std::uint32_t>(identity, layout.flagsOffset) & kIsInvalidEHandleFlag)) & kHandleSerialMask;
    return serial << kHandleSerialShift | (handle & kEntityHandleIndexMask);
}

const std::byte* IdentityOf(const void* entity, const EntityLayout& layout)
{
    return entity == nullptr ? nullptr : Read<const std::byte*>(entity, layout.instanceIdentity);
}

} // namespace

std::optional<EntityLayout> EntityLayoutOf(const ResolutionReport& report)
{
    const auto* feature = FindNativeEngineFeature(features::EntityLookup);
    if (feature == nullptr || !EvaluateEngineFeature(report, *feature).available) return std::nullopt;
    return EntityLayout{ OffsetOf(report, layouts::EntityIdentitySize), OffsetOf(report, layouts::EntityIdentityHandle),
                         OffsetOf(report, kInstanceIdentityKey), OffsetOf(report, kIdentityFlagsKey),
                         OffsetOf(report, kIdentityDesignerNameKey) };
}

void* EntityByIndex(const void* const* identityChunks, int index, const EntityLayout& layout)
{
    if (index < 0 || index >= kMaxEntities - 1) return nullptr;
    const auto* identity = IdentityAt(identityChunks, index, layout);
    if (identity == nullptr ||
        (Read<std::uint32_t>(identity, layout.handleOffset) & kEntityHandleIndexMask) != static_cast<std::uint32_t>(index))
        return nullptr;
    return Read<void*>(identity, 0);
}

void* EntityByHandle(const void* const* identityChunks, std::uint32_t handle, const EntityLayout& layout)
{
    if (handle == kInvalidEntityHandle) return nullptr;
    const auto* identity = IdentityAt(identityChunks, static_cast<int>(handle & kEntityHandleIndexMask), layout);
    if (identity == nullptr || HandleOfIdentity(identity, layout) != handle) return nullptr;
    return Read<void*>(identity, 0);
}

std::uint32_t HandleOfEntity(const void* entity, const EntityLayout& layout)
{
    const auto* identity = IdentityOf(entity, layout);
    return identity == nullptr ? kInvalidEntityHandle : HandleOfIdentity(identity, layout);
}

const char* DesignerNameOfEntity(const void* entity, const EntityLayout& layout)
{
    const auto* identity = IdentityOf(entity, layout);
    if (identity == nullptr) return nullptr;
    const auto* name = Read<const char*>(identity, layout.designerName);
    return name == nullptr ? "" : name;
}

} // namespace counterstrikesharp::bindings
