#pragma once

// Layout Checks (GLOSSARY.md, ADR-0007): engine struct layouts CounterStrikeSharp relies on outside the schema fields, each
// a Layout Binding in the Resolution Report. The ones the schema describes are read from it at boot: each value is
// derived from the server schema's class sizes and field offsets, so it follows the game. A layout whose class or field
// the schema lacks, or whose derived value cannot be the layout, fails with LayoutMismatch. Every Layout Binding is then
// confirmed by its self-test (core/self_tests.h): the identity handle, pawn pointer and VData pointer are not schema
// fields but inferred from the fields around them. Layouts the schema does not describe (the schema system's own
// structs, ConVarData, KeyValues3, CGlobalVars) are confirmed by their self-test alone. Pure: the schema arrives as
// SchemaClassLayout, so tests/native drives it with a fake schema.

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
    std::string name{}; // the class's name as the schema reports it (the schema system self-test reads it back)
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
// Layouts only a self-test confirms (value 0): the schema system's structs and the Utl containers our schema lookup
// caches fields in; ConVarData (and the compiled convar.cpp around it); KeyValues3; CGlobalVars.
inline constexpr std::string_view SchemaSystem = "SchemaClassInfoData_t";
inline constexpr std::string_view ConVars = "ConVarData";
inline constexpr std::string_view KeyValues = "KeyValues3";
inline constexpr std::string_view GlobalVars = "CGlobalVars";
} // namespace layouts

// The value of the named layout read through findClass; nullopt (LayoutMismatch) when a class or field it needs is
// missing, the key names no layout, or the value cannot be the layout (it would overlap the fields around it, or leave
// room for a member the schema does not list). A layout only a self-test confirms is 0, schema or not.
std::optional<std::int64_t> DeriveLayout(std::string_view key, const SchemaClassFinder& findClass);

// True for the layouts derived from the schema (a failed schema system self-test fails them with the schema fields).
bool IsSchemaLayout(std::string_view key);

} // namespace counterstrikesharp::bindings
