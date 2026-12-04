#pragma once

// The core's entity reads (ADR-0007): the game's entity system read through the entity layouts in the Resolution Report
// (core/entity_layout.h), never through the SDK's compiled CEntityIdentity (GetEntityInstance, GetEntityIndex,
// GetRefEHandle, GetClassname, CHandle::Get; eng/layouts/entity-reads-guard.sh keeps them out of src/). A caller takes
// the layout first, nullopt while cssharp.entity/lookup is disabled: natives then throw (RequireEntityLayout in
// scripting/engine_feature_natives.h), hooks skip (LayoutForHook). Game thread.
// shortcut: the identity chunk array (CEntitySystem::m_EntityList) is still read at its compiled offset, as managed
// EntitySystem does. The entity identity self-test reads through it, so a move disables cssharp.entity/lookup instead of
// misreading; give it a Layout Binding if Valve moves it.

#include <optional>
#include <string_view>

#include <entityhandle.h>

#include "core/entity_layout.h"

class CEntityInstance;

namespace counterstrikesharp::entities {

using bindings::EntityLayout;

// The current report's entity layouts; nullopt while cssharp.entity/lookup is disabled.
std::optional<EntityLayout> CurrentLayout();

// CurrentLayout(), or nullopt after warning once per hook (warned: the hook's own flag) that it skips what.
// shortcut: the flag lives as long as the core image, which stays mapped across `meta unload` (its STB_GNU_UNIQUE symbols
// make it NODELETE), so a reloaded core still without entity lookups skips silently (its startup report still names the
// Engine Feature); reset the flags on load if the per-hook line is needed after a reload.
std::optional<EntityLayout> LayoutForHook(bool& warned, std::string_view what);

// The entity at an index, or with a handle; nullptr when there is none (or no entity system yet).
CEntityInstance* ByIndex(const EntityLayout& layout, int index);
CEntityInstance* ByHandle(const EntityLayout& layout, CEntityHandle handle);

// The entity's handle; invalid for nullptr. Its index is the handle's GetEntryIndex().
CEntityHandle HandleOf(const EntityLayout& layout, const CEntityInstance* entity);

// The entity's designer name; nullptr for nullptr.
const char* DesignerNameOf(const EntityLayout& layout, const CEntityInstance* entity);

} // namespace counterstrikesharp::entities
