#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/binding_resolver.h"
#include "core/engine_features.h"
#include "core/layouts.h"

using namespace counterstrikesharp::bindings;

namespace {

// The layouts as the current build lays them out (the constants the Layout Checks replaced).
std::map<std::string, SchemaClassLayout, std::less<>> CurrentSchema()
{
    return {
        { "CEntityIdentity", { 0x70, { { "m_nameStringTableIndex", 0x14, 4 }, { "m_name", 0x18, 8 }, { "m_flags", 0x30, 4 } } } },
        { "CPlayerPawnComponent", { 72, { { "__m_pChainEntity", 0x8, 40 }, { "m_pComponentGraphController", 0x30, 8 } } } },
        { "CBaseEntity", { 0x700, { { "m_flMoveDoneTime", 1528, 4 }, { "m_nSubclassID", 1532, 4 }, { "m_flAnimTime", 1544, 4 } } } },
    };
}

SchemaClassFinder FinderOver(std::map<std::string, SchemaClassLayout, std::less<>> schema)
{
    return [schema = std::move(schema)](std::string_view name) -> std::optional<SchemaClassLayout> {
        const auto found = schema.find(name);
        if (found == schema.end()) return std::nullopt;
        return found->second;
    };
}

std::vector<BindingDeclaration> LayoutDeclarations()
{
    return { { std::string(layouts::EntityIdentitySize), BindingKind::Layout, "server" },
             { std::string(layouts::EntityIdentityHandle), BindingKind::Layout, "server" },
             { std::string(layouts::PawnComponentPawn), BindingKind::Layout, "server" },
             { std::string(layouts::SubclassVData), BindingKind::Layout, "server" } };
}

ResolutionReport ResolveOver(std::map<std::string, SchemaClassLayout, std::less<>> schema)
{
    ModuleImage server;
    server.findSchemaClass = FinderOver(std::move(schema));
    const auto declarations = LayoutDeclarations();
    return ResolveBindings("b", {}, { { "server", server } }, declarations);
}

// Engine Features as the managed catalog declares them, plus one that needs no layout.
const std::vector<EngineFeatureDeclaration> kFeatures{
    { "test/entity-lookup",
      { { std::string(layouts::EntityIdentitySize), BindingKind::Layout },
        { std::string(layouts::EntityIdentityHandle), BindingKind::Layout } } },
    { "test/services-pawn", { { std::string(layouts::PawnComponentPawn), BindingKind::Layout } } },
    { "test/vdata", { { std::string(layouts::SubclassVData), BindingKind::Layout } } },
};

std::vector<std::string> Disabled(const ResolutionReport& report)
{
    std::vector<std::string> names;
    for (const auto& feature : kFeatures)
        if (!EvaluateEngineFeature(report, feature).available) names.push_back(feature.name);
    return names;
}

} // namespace

TEST_CASE("Layout Bindings derive from the schema the values they replace")
{
    const auto report = ResolveOver(CurrentSchema());
    for (const auto& binding : report.Bindings())
    {
        CAPTURE(binding.key);
        CHECK(binding.Resolved());
        CHECK(binding.kind == BindingKind::Layout);
    }
    CHECK(report.Find(layouts::EntityIdentitySize)->offset == 0x70);
    CHECK(report.Find(layouts::EntityIdentityHandle)->offset == 0x10);
    CHECK(report.Find(layouts::PawnComponentPawn)->offset == 0x38);
    CHECK(report.Find(layouts::SubclassVData)->offset == 4);
    CHECK(Disabled(report).empty());
}

TEST_CASE("Layout Bindings follow the schema across the incidents they cover")
{
    auto schema = CurrentSchema();

    SUBCASE("Oct 2025: before, CEntityIdentity was 0x78 with the handle at the same place")
    {
        schema["CEntityIdentity"].size = 0x78;
        const auto report = ResolveOver(schema);
        CHECK(report.Find(layouts::EntityIdentitySize)->offset == 0x78);
        CHECK(report.Find(layouts::EntityIdentityHandle)->offset == 0x10);
    }
    SUBCASE("Jan 2026: before m_pComponentGraphController the pawn sat at +0x30")
    {
        schema["CPlayerPawnComponent"] = { 64, { { "__m_pChainEntity", 0x8, 40 } } };
        // The derivation needs the field it reads after: without it the layout is not derived, so it fails.
        CHECK(ResolveOver(schema).Find(layouts::PawnComponentPawn)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("Feb 2024: an 8-aligned m_nSubclassID puts the VData pointer at +8")
    {
        schema["CBaseEntity"].fields = { { "m_nSubclassID", 1528, 4 }, { "m_flAnimTime", 1544, 4 } };
        CHECK(ResolveOver(schema).Find(layouts::SubclassVData)->offset == 8);
    }
}

TEST_CASE("A missing schema class or field fails its Layout Bindings with LayoutMismatch and disables exactly their Engine Features")
{
    auto schema = CurrentSchema();

    SUBCASE("class missing")
    {
        schema.erase("CEntityIdentity");
        const auto report = ResolveOver(schema);
        CHECK(report.Find(layouts::EntityIdentitySize)->reason == FailureReason::LayoutMismatch);
        CHECK(report.Find(layouts::EntityIdentityHandle)->reason == FailureReason::LayoutMismatch);
        CHECK(report.Find(layouts::PawnComponentPawn)->Resolved());
        CHECK(Disabled(report) == std::vector<std::string>{ "test/entity-lookup" });
        CHECK(DescribeUnavailable(report, kFeatures[0]) ==
              "Engine Feature test/entity-lookup is disabled (sizeof(CEntityIdentity): layout mismatch)");
    }
    SUBCASE("field missing")
    {
        schema["CBaseEntity"].fields = { { "m_flAnimTime", 1544, 4 } };
        const auto report = ResolveOver(schema);
        CHECK(report.Find(layouts::SubclassVData)->reason == FailureReason::LayoutMismatch);
        CHECK(Disabled(report) == std::vector<std::string>{ "test/vdata" });
    }
    SUBCASE("a field the schema cannot size")
    {
        schema["CPlayerPawnComponent"].fields[1].size = 0;
        CHECK(Disabled(ResolveOver(schema)) == std::vector<std::string>{ "test/services-pawn" });
    }
    SUBCASE("no schema lookup at all")
    {
        const auto declarations = LayoutDeclarations();
        const auto report = ResolveBindings("b", {}, { { "server", ModuleImage{} } }, declarations);
        CHECK(Disabled(report).size() == kFeatures.size());
    }
}

TEST_CASE("A derived layout that does not fit between the fields around it fails with LayoutMismatch")
{
    auto schema = CurrentSchema();

    SUBCASE("the identity handle would overlap the instance and class pointers")
    {
        schema["CEntityIdentity"].fields[0].offset = 0x10;
        CHECK(ResolveOver(schema).Find(layouts::EntityIdentityHandle)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("the pawn pointer would run past the class")
    {
        schema["CPlayerPawnComponent"].size = 0x3C;
        CHECK(ResolveOver(schema).Find(layouts::PawnComponentPawn)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("the VData pointer would overlap the next field")
    {
        schema["CBaseEntity"].fields[2].offset = 1540;
        CHECK(ResolveOver(schema).Find(layouts::SubclassVData)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("the hole after m_nSubclassID has room for another pointer")
    {
        schema["CBaseEntity"].fields[2].offset = 1552;
        CHECK(ResolveOver(schema).Find(layouts::SubclassVData)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("m_nSubclassID is the last field: the class end bounds the hole")
    {
        schema["CBaseEntity"].fields.pop_back();
        schema["CBaseEntity"].size = 1544;
        CHECK(ResolveOver(schema).Find(layouts::SubclassVData)->offset == 4);
        schema["CBaseEntity"].size = 1540;
        CHECK(ResolveOver(schema).Find(layouts::SubclassVData)->reason == FailureReason::LayoutMismatch);
    }
    SUBCASE("a member the schema does not list could sit before the identity handle")
    {
        schema["CEntityIdentity"].fields[0].offset = 0x18;
        CHECK(ResolveOver(schema).Find(layouts::EntityIdentityHandle)->reason == FailureReason::LayoutMismatch);
    }
}

TEST_CASE("Every core Layout Binding is declared, whatever Gamedata holds")
{
    const auto declarations = CoreBindingDeclarations({});
    for (const auto& expected : LayoutDeclarations())
    {
        CAPTURE(expected.key);
        const auto found = std::find_if(declarations.begin(), declarations.end(), [&](const BindingDeclaration& declaration) {
            return declaration.key == expected.key;
        });
        REQUIRE(found != declarations.end());
        CHECK(found->kind == BindingKind::Layout);
        CHECK(found->library == "server");
    }
    // Entity lookups also need CEntityInstance::m_pEntity, a plain schema field.
    CHECK(std::any_of(declarations.begin(), declarations.end(), [](const BindingDeclaration& declaration) {
        return declaration.key == "CEntityInstance::m_pEntity" && declaration.kind == BindingKind::SchemaField;
    }));
}

TEST_CASE("The report names Layout Bindings and LayoutMismatch for managed")
{
    auto schema = CurrentSchema();
    schema.erase("CBaseEntity");
    const auto json = nlohmann::json::parse(ResolutionReportToJson(ResolveOver(schema), {}));
    for (const auto& binding : json["bindings"])
    {
        CHECK(binding["kind"] == "Layout");
        if (binding["key"] == layouts::SubclassVData) CHECK(binding["reason"] == "LayoutMismatch");
    }
}

namespace {
// A class of the committed schema dump (managed/CounterStrikeSharp.SchemaGen/Schema/server.json), server scope first.
std::optional<SchemaClassLayout> DumpedClass(const nlohmann::json& dump, std::string_view name)
{
    const auto& defs = dump["defs"];
    const nlohmann::json* found = nullptr;
    for (const auto& def : defs)
    {
        if (def.value("type", "") != "class" || def.value("name", "") != name) continue;
        const auto scope = def.value("scope", "");
        if (scope == "libserver.so" || (found == nullptr && scope == "!GlobalTypes")) found = &def;
    }
    if (found == nullptr) return std::nullopt;

    SchemaClassLayout layout{ (*found)["size"].get<std::int64_t>(), {} };
    for (const auto& member : (*found)["traits"].value("members", nlohmann::json::array()))
    {
        const auto& type = member["traits"]["subtype"];
        std::int64_t size = 0;
        if (type["type"] == "ptr") size = 8;
        else if (type.contains("size"))
            size = type["size"].get<std::int64_t>();
        else if (type.contains("ref_idx"))
            size = defs[type["ref_idx"].get<std::size_t>()].value("size", 0);
        layout.fields.push_back({ member["name"].get<std::string>(), member["offset"].get<std::int64_t>(), size });
    }
    return layout;
}
} // namespace

TEST_CASE("On the committed schema dump the derived layouts equal the constants they replace")
{
    std::ifstream stream(CSSHARP_SCHEMA_DUMP_PATH);
    REQUIRE(stream.good());
    const auto dump = nlohmann::json::parse(stream);
    CAPTURE(dump["game_info"]["PatchVersion"].get<std::string>());
    const SchemaClassFinder find = [&](std::string_view name) {
        return DumpedClass(dump, name);
    };

    CHECK(DeriveLayout(layouts::EntityIdentitySize, find) == 0x70);
    CHECK(DeriveLayout(layouts::EntityIdentityHandle, find) == 0x10);
    CHECK(DeriveLayout(layouts::PawnComponentPawn, find) == 0x38);
    CHECK(DeriveLayout(layouts::SubclassVData, find) == 4);
}
