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
// pooled-string table, so the core needs neither its lock (tier0's CAtomicMutex) nor its layout. The rest follows the
// SDK's code.

#include "core/core_bindings.h"

#include "entity2/entityclass.h"
#include "entity2/entityidentity.h"
#include "entity2/entityinstance.h"
#include "engine2/igameresourceservice.h"
#include "gameentitysystem.h"

CGameEntitySystem* GameEntitySystem()
{
    if (!g_pGameResourceServiceServer) return nullptr;

    return static_cast<CGameEntitySystem*>(
        static_cast<CGameResourceService*>(g_pGameResourceServiceServer)->m_pEntityResourceManifestHandler);
}

CEntityIdentity* CEntitySystem::GetEntityIdentity(CEntityIndex entnum)
{
    if (entnum.Get() <= -1 || entnum.Get() >= (MAX_TOTAL_ENTITIES - 1)) return nullptr;

    CEntityIdentity* pChunkToUse = m_EntityList.m_pIdentityChunks[entnum.Get() / MAX_ENTITIES_IN_LIST];
    if (!pChunkToUse) return nullptr;

    CEntityIdentity* pIdentity = &pChunkToUse[entnum.Get() % MAX_ENTITIES_IN_LIST];
    if (pIdentity->GetEntityIndex() != entnum) return nullptr;

    return pIdentity;
}

CEntityIdentity* CEntitySystem::GetEntityIdentity(const CEntityHandle& hEnt)
{
    if (!hEnt.IsValid()) return nullptr;

    CEntityIdentity* pChunkToUse = m_EntityList.m_pIdentityChunks[hEnt.GetEntryIndex() / MAX_ENTITIES_IN_LIST];
    if (!pChunkToUse) return nullptr;

    CEntityIdentity* pIdentity = &pChunkToUse[hEnt.GetEntryIndex() % MAX_ENTITIES_IN_LIST];
    if (pIdentity->GetRefEHandle() != hEnt) return nullptr;

    return pIdentity;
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
// shortcut: an entity renamed after a newer one took the name is found after it, not before; look the name up through
// an engine binding if a plugin depends on that. O(active entities) per lookup, fine for GetEHandle's rare calls.
CEntityHandle CEntitySystem::FindFirstEntityHandleByName(const char* szName, WorldGroupId_t hWorldGroupId)
{
    if (!szName || !*szName) return CEntityHandle();

    if (szName[0] == '!')
    {
        CEntityInstance* pEntity = FindEntityProcedural(szName);
        return pEntity ? pEntity->GetRefEHandle() : CEntityHandle();
    }

    for (CEntityIdentity* pIdentity = m_EntityList.m_pFirstActiveEntity; pIdentity; pIdentity = pIdentity->m_pNext)
    {
        if ((pIdentity->m_flags & EF_MARKED_FOR_DELETE) != 0 || !pIdentity->m_name.IsValid()) continue;
        if (hWorldGroupId != WorldGroupId_t() && hWorldGroupId != pIdentity->m_worldGroupId) continue;
        if (pIdentity->NameMatches(szName)) return pIdentity->m_pInstance->GetRefEHandle();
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
