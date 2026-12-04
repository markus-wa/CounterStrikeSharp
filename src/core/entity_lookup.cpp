#include "core/entity_lookup.h"

#include <entity2/entitysystem.h>

#include "core/core_bindings.h"
#include "core/globals.h"
#include "core/log.h"

namespace counterstrikesharp::entities {
namespace {

const void* const* IdentityChunks()
{
    return globals::entitySystem == nullptr ? nullptr
                                            : reinterpret_cast<const void* const*>(globals::entitySystem->m_EntityList.m_pIdentityChunks);
}

} // namespace

std::optional<EntityLayout> CurrentLayout() { return bindings::EntityLayoutOf(bindings::CoreResolutionReport()); }

std::optional<EntityLayout> LayoutForHook(bool& warned, std::string_view what)
{
    auto layout = CurrentLayout();
    if (!layout && !warned)
    {
        warned = true;
        CSSHARP_CORE_WARN("{}, skipping {}", bindings::DescribeUnavailable(bindings::features::EntityLookup), what);
    }
    return layout;
}

CEntityInstance* ByIndex(const EntityLayout& layout, int index)
{
    const auto* chunks = IdentityChunks();
    return chunks == nullptr ? nullptr : static_cast<CEntityInstance*>(bindings::EntityByIndex(chunks, index, layout));
}

CEntityInstance* ByHandle(const EntityLayout& layout, CEntityHandle handle)
{
    const auto* chunks = IdentityChunks();
    return chunks == nullptr ? nullptr : static_cast<CEntityInstance*>(bindings::EntityByHandle(chunks, handle.ToInt(), layout));
}

CEntityHandle HandleOf(const EntityLayout& layout, const CEntityInstance* entity)
{
    return CEntityHandle(bindings::HandleOfEntity(entity, layout));
}

const char* DesignerNameOf(const EntityLayout& layout, const CEntityInstance* entity)
{
    return bindings::DesignerNameOfEntity(entity, layout);
}

} // namespace counterstrikesharp::entities
