#pragma once

// Entity lookups over the entity layouts the Resolution Report holds (Engine Feature cssharp.entity/lookup, ADR-0007),
// as the SDK's CEntitySystem::GetEntityIdentity and CEntityIdentity::GetRefEHandle do them over its compiled
// CEntityIdentity. Pure: they read the memory they are given, so tests/native drives them with fake identity chunks.
// Core code calls them through core/entity_lookup.h.

#include <cstdint>
#include <optional>
#include <string_view>

#include "core/binding_resolver.h"

namespace counterstrikesharp::bindings {

inline constexpr int kIdentitiesPerChunk = 512;
inline constexpr int kMaxEntities = 32768;
inline constexpr std::uint32_t kEntityHandleIndexMask = 0x7FFF;
inline constexpr std::uint32_t kInvalidEntityHandle = 0xFFFFFFFF;

// The schema fields entity lookups read besides the Layout Bindings (core/layouts.h).
inline constexpr std::string_view kInstanceIdentityKey = "CEntityInstance::m_pEntity";
inline constexpr std::string_view kIdentityFlagsKey = "CEntityIdentity::m_flags";
inline constexpr std::string_view kIdentityDesignerNameKey = "CEntityIdentity::m_designerName";

// Byte sizes and offsets. An identity starts with its instance pointer (the identity handle's derivation relies on it).
struct EntityLayout
{
    std::int64_t identitySize = 0; // sizeof(CEntityIdentity), the stride of the identity chunks
    std::int64_t handleOffset = 0; // CEntityIdentity::m_EHandle
    std::int64_t instanceIdentity = 0; // CEntityInstance::m_pEntity
    std::int64_t flagsOffset = 0; // CEntityIdentity::m_flags
    std::int64_t designerName = 0; // CEntityIdentity::m_designerName (a CUtlSymbolLarge: one string pointer)
};

// The entity layouts in report; nullopt while cssharp.entity/lookup is disabled there.
std::optional<EntityLayout> EntityLayoutOf(const ResolutionReport& report);

// The entity (its CEntityInstance) at an index, or with a handle, in identityChunks (the entity system's chunk array);
// nullptr when there is none.
void* EntityByIndex(const void* const* identityChunks, int index, const EntityLayout& layout);
void* EntityByHandle(const void* const* identityChunks, std::uint32_t handle, const EntityLayout& layout);

// The entity's handle, its serial lowered while the identity is flagged EF_IS_INVALID_EHANDLE (as GetRefEHandle);
// kInvalidEntityHandle for no entity, or one without an identity.
std::uint32_t HandleOfEntity(const void* entity, const EntityLayout& layout);

// The entity's designer name (its class name, e.g. "weapon_ak47"); nullptr for no entity, or one without an identity.
const char* DesignerNameOfEntity(const void* entity, const EntityLayout& layout);

} // namespace counterstrikesharp::bindings
