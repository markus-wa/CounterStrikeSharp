/*
 *  This file is part of CounterStrikeSharp.
 *  CounterStrikeSharp is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  CounterStrikeSharp is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with CounterStrikeSharp.  If not, see <https://www.gnu.org/licenses/>. *
 */

// The part of the SDK's entity2/entitysystem.cpp the core links, on Linux, which does not compile that file. Adding and
// removing an entity listener call the engine's own functions (Gamedata signatures of Engine Feature
// cssharp.entity/lifecycle-events), so the engine owns its listener vector's layout. Nothing here touches the engine's
// pooled-string table, so the core needs neither its lock (tier0's CAtomicMutex) nor its layout. Entity identities are
// read through the entity layouts in the Resolution Report (core/entity_lookup.h), not the SDK's compiled
// CEntityIdentity, so neither GetEntityIdentity nor entity2/entityidentity.cpp is linked: a core call into the SDK's
// compiled lookups (GetEntityInstance, CHandle::Get) fails the link guard.

#include <cstring>

#include "core/core_bindings.h"
#include "core/entity_lookup.h"
#include "core/cs2_sdk/schema.h"

#include "entity2/entityclass.h"
#include "entity2/entityidentity.h"
#include "entity2/entityinstance.h"
#include "engine2/igameresourceservice.h"
#include "gameentitysystem.h"
#include "tier0/tier0_strtools.h"

CGameEntitySystem* GameEntitySystem()
{
    if (!g_pGameResourceServiceServer) return nullptr;

    return static_cast<CGameEntitySystem*>(
        static_cast<CGameResourceService*>(g_pGameResourceServiceServer)->m_pEntityResourceManifestHandler);
}

CEntityClass* CEntitySystem::FindClassByName(const char* szClassName)
{
    if (!szClassName || !*szClassName) return nullptr;

    unsigned short idx = m_entClassesByCPPClassname.Find(szClassName);
    if (idx == m_entClassesByCPPClassname.InvalidIndex()) return nullptr;

    return m_entClassesByCPPClassname[idx];
}

// For CEntityKeyValues::GetEHandle of a name. The SDK looks an exact name up in the engine's name index by its pooled
// string; this compares names (ignoring case, as the pool does) on the active entities instead, as the SDK does for a
// wildcard. Of several entities with one name the engine's index gives the most recently named; the active list starts
// at the most recently added entity, so this finds the same one (live test NameLookupFindsTheMostRecentlyNamedEntity...).
// Reads the identities through the entity layouts and the schema; no entity is found while cssharp.entity/lookup is
// disabled (warned once) or a field it reads is missing from the schema (logged once).
// shortcut: an entity renamed after a newer one took the name is found after it, not before; look the name up through
// an engine binding if a plugin depends on that. O(active entities) per lookup, fine for GetEHandle's rare calls.
CEntityHandle CEntitySystem::FindFirstEntityHandleByName(const char* szName, WorldGroupId_t hWorldGroupId)
{
    using namespace counterstrikesharp;
    if (!szName || !*szName) return CEntityHandle();

    static bool warned = false;
    const auto layout = entities::LayoutForHook(warned, "entity name lookups (CEntityKeyValues::GetEHandle)");
    if (!layout) return CEntityHandle();

    if (szName[0] == '!') return entities::HandleOf(*layout, FindEntityProcedural(szName));

    static const auto next = schema::FindField("CEntityIdentity", "m_pNext");
    static const auto name = schema::FindField("CEntityIdentity", "m_name");
    static const auto worldGroup = schema::FindField("CEntityIdentity", "m_worldGroupId");
    if (!next || !name || !worldGroup) return CEntityHandle();

    const auto read = [](const std::byte* identity, std::int64_t offset, auto value) {
        std::memcpy(&value, identity + offset, sizeof(value));
        return value;
    };
    for (auto* identity = reinterpret_cast<const std::byte*>(m_EntityList.m_pFirstActiveEntity); identity;
         identity = read(identity, next->offset, static_cast<const std::byte*>(nullptr)))
    {
        const auto* identityName = read(identity, name->offset, static_cast<const char*>(nullptr));
        if ((read(identity, layout->flagsOffset, std::uint32_t{}) & EF_MARKED_FOR_DELETE) != 0 || identityName == nullptr) continue;
        if (hWorldGroupId != WorldGroupId_t() && hWorldGroupId != read(identity, worldGroup->offset, WorldGroupId_t())) continue;
        if (V_CompareNameWithWildcards(szName, identityName) == 0)
            return entities::HandleOf(*layout, read(identity, 0, static_cast<const CEntityInstance*>(nullptr)));
    }
    return CEntityHandle();
}

namespace {
using ListenerFunction = void (*)(CGameEntitySystem*, IEntityListener*);

// Null while cssharp.entity/lifecycle-events is unresolved; callers check the Engine Feature first.
void CallEngine(std::string_view key, CGameEntitySystem* pSystem, IEntityListener* pListener)
{
    if (auto* function = reinterpret_cast<ListenerFunction>(counterstrikesharp::bindings::GetBindingAddress(key)))
        function(pSystem, pListener);
}
} // namespace

void CGameEntitySystem::AddListenerEntity(IEntityListener* pListener)
{
    CallEngine("CGameEntitySystem_AddListenerEntity", this, pListener);
}

void CGameEntitySystem::RemoveListenerEntity(IEntityListener* pListener)
{
    CallEngine("CGameEntitySystem_RemoveListenerEntity", this, pListener);
}
