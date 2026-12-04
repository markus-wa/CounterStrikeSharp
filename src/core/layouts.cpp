#include "core/layouts.h"

#include <algorithm>

namespace counterstrikesharp::bindings {
namespace {

constexpr std::int64_t kPointerSize = 8;
constexpr std::int64_t kEntityHandleSize = 4;

const SchemaClassLayout::Field* FindField(const SchemaClassLayout& layout, std::string_view name)
{
    const auto field = std::find_if(layout.fields.begin(), layout.fields.end(), [&](const SchemaClassLayout::Field& candidate) {
        return candidate.name == name;
    });
    return field == layout.fields.end() ? nullptr : &*field;
}

// The offset of the first field after `offset`, nullopt if none follows it.
std::optional<std::int64_t> NextFieldOffset(const SchemaClassLayout& layout, std::int64_t offset)
{
    std::optional<std::int64_t> next;
    for (const auto& field : layout.fields)
        if (field.offset > offset && (!next || field.offset < *next)) next = field.offset;
    return next;
}

std::optional<std::int64_t> IdentitySize(const SchemaClassLayout& identity)
{
    if (identity.size <= 0) return std::nullopt;
    return identity.size;
}

std::optional<std::int64_t> IdentityHandle(const SchemaClassLayout& identity)
{
    const auto first = NextFieldOffset(identity, -1);
    if (!first) return std::nullopt;
    const std::int64_t handle = *first - kEntityHandleSize;
    // Right after m_pInstance and m_pClass: overlapping them, or leaving room for a member the schema does not list,
    // means the handle is not where it is inferred.
    if (handle < 2 * kPointerSize || handle >= 2 * kPointerSize + kEntityHandleSize) return std::nullopt;
    return handle;
}

std::optional<std::int64_t> PawnComponentPawn(const SchemaClassLayout& component)
{
    const auto* controller = FindField(component, "m_pComponentGraphController");
    if (controller == nullptr || controller->size <= 0) return std::nullopt;
    const std::int64_t pawn = controller->offset + controller->size;
    if (pawn % kPointerSize != 0 || pawn + kPointerSize > component.size) return std::nullopt;
    return pawn;
}

std::optional<std::int64_t> SubclassVData(const SchemaClassLayout& entity)
{
    const auto* subclass = FindField(entity, "m_nSubclassID");
    if (subclass == nullptr || subclass->size <= 0) return std::nullopt;
    const std::int64_t end = subclass->offset + subclass->size;
    const std::int64_t vdata = (end + kPointerSize - 1) / kPointerSize * kPointerSize;
    // The pointer fills the hole up to the next field (or the class end): it must fit, and no other pointer may.
    const auto holeEnd = NextFieldOffset(entity, subclass->offset).value_or(entity.size);
    if (holeEnd < vdata + kPointerSize || holeEnd >= vdata + 2 * kPointerSize) return std::nullopt;
    return vdata - subclass->offset;
}

struct SchemaLayout
{
    std::string_view key;
    std::string_view className;
    std::optional<std::int64_t> (*derive)(const SchemaClassLayout&);
};

// No class: a layout only its self-test confirms.
constexpr SchemaLayout kLayouts[]{
    { layouts::EntityIdentitySize, "CEntityIdentity", IdentitySize },
    { layouts::EntityIdentityHandle, "CEntityIdentity", IdentityHandle },
    { layouts::PawnComponentPawn, "CPlayerPawnComponent", PawnComponentPawn },
    { layouts::SubclassVData, "CBaseEntity", SubclassVData },
    { layouts::SchemaSystem, {}, nullptr },
    { layouts::ConVars, {}, nullptr },
    { layouts::KeyValues, {}, nullptr },
    { layouts::GlobalVars, {}, nullptr },
};

const SchemaLayout* FindLayout(std::string_view key)
{
    const auto* layout = std::find_if(std::begin(kLayouts), std::end(kLayouts), [&](const SchemaLayout& candidate) {
        return candidate.key == key;
    });
    return layout == std::end(kLayouts) ? nullptr : layout;
}

} // namespace

std::optional<std::int64_t> DeriveLayout(std::string_view key, const SchemaClassFinder& findClass)
{
    const auto* layout = FindLayout(key);
    if (layout == nullptr) return std::nullopt;
    if (layout->derive == nullptr) return 0;
    if (!findClass) return std::nullopt;
    const auto schemaClass = findClass(layout->className);
    if (!schemaClass) return std::nullopt;
    return layout->derive(*schemaClass);
}

bool IsSchemaLayout(std::string_view key)
{
    const auto* layout = FindLayout(key);
    return layout != nullptr && layout->derive != nullptr;
}

} // namespace counterstrikesharp::bindings
