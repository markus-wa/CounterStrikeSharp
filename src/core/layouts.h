#pragma once

// Layout Checks (GLOSSARY.md, ADR-0007): engine struct layouts CounterStrikeSharp relies on outside the schema fields, each
// a Layout Binding in the Resolution Report. The ones the schema describes are read from it at boot: each value is
// derived from the server schema's class sizes and field offsets, so it follows the game. A layout whose class or field
// the schema lacks, or whose derived value cannot be the layout, fails with LayoutMismatch. Pure: the schema arrives as
// SchemaClassLayout, so tests/native drives it with a fake schema.
// shortcut: the identity handle, pawn pointer and VData pointer are not schema fields but inferred from the fields around
// them, confirmed only by the live smoke suite (LayoutTests: services-pawn round trip, VData RTTI probe); confirm them at
// boot with ticket 08's self-tests.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace counterstrikesharp::bindings {

// One schema class as Layout Checks read it: its size and its own fields (not its base classes').
struct SchemaClassLayout
{
    struct Field
    {
        std::string name;
        std::int64_t offset = 0;
        std::int64_t size = 0; // 0 when the schema cannot size the field's type
    };

    std::int64_t size = 0;
    std::vector<Field> fields;
};

// The server schema's class by name; nullopt when the schema has none.
using SchemaClassFinder = std::function<std::optional<SchemaClassLayout>(std::string_view className)>;

// Layout Binding keys: what each layout is. Values are byte sizes or offsets. Names are permanent (they appear in
// reports and managed helpers read them by key).
namespace layouts {
// Size of CEntityIdentity: the stride of the entity system's identity chunks.
inline constexpr std::string_view EntityIdentitySize = "sizeof(CEntityIdentity)";
// CEntityIdentity's entity handle (not a schema field): right before its first schema field, after the instance and class
// pointers.
inline constexpr std::string_view EntityIdentityHandle = "CEntityIdentity::m_EHandle";
// CPlayerPawnComponent's pointer to its pawn (not a schema field): right after m_pComponentGraphController.
inline constexpr std::string_view PawnComponentPawn = "CPlayerPawnComponent::m_pPawn";
// The entity's VData pointer (not a schema field), relative to CBaseEntity::m_nSubclassID: the first pointer-aligned
// offset after the subclass token.
inline constexpr std::string_view SubclassVData = "CBaseEntity::m_nSubclassID.m_pVData";
} // namespace layouts

// The value of the named layout read through findClass; nullopt (LayoutMismatch) when a class or field it needs is
// missing, the key names no layout, or the value cannot be the layout (it would overlap the fields around it, or leave
// room for a member the schema does not list).
std::optional<std::int64_t> DeriveLayout(std::string_view key, const SchemaClassFinder& findClass);

} // namespace counterstrikesharp::bindings
