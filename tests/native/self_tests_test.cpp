#include <doctest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/binding_resolver.h"
#include "core/engine_features.h"
#include "core/layouts.h"
#include "core/self_tests.h"

using namespace counterstrikesharp::bindings;

// Global classes (Itanium-mangled "<length><name>", as the engine's VData classes are) for the VData check.
struct SelfTestWeaponVData
{
    virtual ~SelfTestWeaponVData() = default;
};
struct SelfTestNotData
{
    virtual ~SelfTestNotData() = default;
};

namespace {

using std::chrono::milliseconds;

// Every core Binding resolved, Layouts included: the report a healthy boot builds before its self-tests.
ResolutionReport HealthyReport()
{
    std::vector<BindingResult> bindings;
    for (const auto& declaration : CoreBindingDeclarations({}))
    {
        BindingResult binding;
        binding.key = declaration.key;
        binding.kind = declaration.kind;
        binding.status = BindingStatus::Resolved;
        binding.library = declaration.library;
        bindings.push_back(binding);
    }
    return ResolutionReport("b", std::move(bindings));
}

// Engine Features as both catalogs declare them: native's, plus managed's layout ones (ManagedEngineFeatures.cs).
std::vector<EngineFeatureDeclaration> Catalog()
{
    std::vector<EngineFeatureDeclaration> features(NativeEngineFeatures().begin(), NativeEngineFeatures().end());
    features.push_back({ "cssharp.entity/lookup",
                         { { std::string(layouts::EntityIdentitySize), BindingKind::Layout },
                           { std::string(layouts::EntityIdentityHandle), BindingKind::Layout },
                           { "CEntityInstance::m_pEntity", BindingKind::SchemaField } } });
    features.push_back({ "cssharp.player/services-pawn", { { std::string(layouts::PawnComponentPawn), BindingKind::Layout } } });
    features.push_back({ "cssharp.entity/vdata", { { std::string(layouts::SubclassVData), BindingKind::Layout } } });
    return features;
}

std::vector<std::string> Disabled(const ResolutionReport& report)
{
    std::vector<std::string> names;
    for (const auto& feature : Catalog())
        if (!EvaluateEngineFeature(report, feature).available) names.push_back(feature.name);
    std::sort(names.begin(), names.end());
    return names;
}

BindingStatus StatusOf(const ResolutionReport& report, std::string_view key)
{
    const auto* binding = report.Find(key);
    REQUIRE(binding != nullptr);
    return binding->status;
}

std::vector<std::string_view> Keys(std::initializer_list<std::string_view> keys) { return keys; }

} // namespace

// --- The report ---

TEST_CASE("Every Layout Binding is pending until its self-test runs, and its Engine Features stay available")
{
    const auto pending = WithLayoutsPending(HealthyReport());
    for (const auto& binding : pending.Bindings())
    {
        CAPTURE(binding.key);
        CHECK(binding.status == (binding.kind == BindingKind::Layout ? BindingStatus::Pending : BindingStatus::Resolved));
    }
    CHECK(Disabled(pending).empty());
    CHECK(FormatBindingSummary(pending).find("8 pending self-test") != std::string::npos);
}

TEST_CASE("Each self-test's outcome lands on exactly its Layout Bindings")
{
    const auto pending = WithLayoutsPending(HealthyReport());
    const auto keys = Keys({ layouts::EntityIdentitySize, layouts::EntityIdentityHandle });

    const auto passed = WithSelfTest(pending, keys, SelfTestOutcome::Passed);
    CHECK(StatusOf(passed, layouts::EntityIdentitySize) == BindingStatus::Resolved);
    CHECK(StatusOf(passed, layouts::EntityIdentityHandle) == BindingStatus::Resolved);
    CHECK(StatusOf(passed, layouts::PawnComponentPawn) == BindingStatus::Pending);

    const auto notRun = WithSelfTest(pending, keys, SelfTestOutcome::NotRun);
    CHECK(StatusOf(notRun, layouts::EntityIdentitySize) == BindingStatus::Unverified);
    CHECK(Disabled(notRun).empty());

    const auto failed = WithSelfTest(pending, keys, SelfTestOutcome::Failed);
    CHECK(StatusOf(failed, layouts::EntityIdentitySize) == BindingStatus::Failed);
    CHECK(failed.Find(layouts::EntityIdentityHandle)->reason == FailureReason::LayoutMismatch);
    CHECK(Disabled(failed) == std::vector<std::string>{ "cssharp.entity/lookup" });

    // A later outcome never revives a failed Binding.
    CHECK(StatusOf(WithSelfTest(failed, keys, SelfTestOutcome::Passed), layouts::EntityIdentitySize) == BindingStatus::Failed);
}

TEST_CASE("A failed self-test disables exactly the Engine Features that declare its layout")
{
    const auto pending = WithLayoutsPending(HealthyReport());
    const auto failing = [&](std::string_view key) {
        const std::string_view keys[]{ key };
        return Disabled(WithSelfTest(pending, keys, SelfTestOutcome::Failed));
    };

    CHECK(failing(layouts::ConVars) == std::vector<std::string>{ "cssharp.commands/add-command", "cssharp.commands/console-dispatch",
                                                                 "cssharp.convars/change-events", "cssharp.convars/create",
                                                                 "cssharp.convars/find", "cssharp.convars/read", "cssharp.convars/write",
                                                                 "cssharp.player/execute-client-command-from-server" });
    CHECK(failing(layouts::GlobalVars) == std::vector<std::string>{ "cssharp.server/global-vars" });
    CHECK(failing(layouts::KeyValues) == std::vector<std::string>{ "cssharp.entity/key-values" });
    CHECK(failing(layouts::PawnComponentPawn) == std::vector<std::string>{ "cssharp.player/services-pawn" });
    CHECK(failing(layouts::SubclassVData) == std::vector<std::string>{ "cssharp.entity/vdata" });
}

TEST_CASE("A failed schema system self-test fails every schema-read Binding with LayoutMismatch, and nothing else")
{
    auto bindings = WithLayoutsPending(HealthyReport()).Bindings();
    // Resolution without a schema already failed this one for another reason: the schema self-test is the cause.
    for (auto& binding : bindings)
        if (binding.key == "CCSPlayerController::m_hPlayerPawn")
        {
            binding.status = BindingStatus::Failed;
            binding.reason = FailureReason::SchemaClassMissing;
        }
    const auto keys = Keys({ layouts::SchemaSystem });
    const auto failed = WithSelfTest(ResolutionReport("b", bindings), keys, SelfTestOutcome::Failed);

    for (const auto& binding : failed.Bindings())
    {
        CAPTURE(binding.key);
        const bool schemaRead =
            binding.kind == BindingKind::SchemaField || IsSchemaLayout(binding.key) || binding.key == layouts::SchemaSystem;
        CHECK(binding.Resolved() == !schemaRead);
        if (schemaRead) CHECK(binding.reason == FailureReason::LayoutMismatch);
    }
    CHECK(StatusOf(failed, layouts::ConVars) == BindingStatus::Pending);
    const auto disabled = Disabled(failed);
    CHECK(std::find(disabled.begin(), disabled.end(), "cssharp.entity/lookup") != disabled.end());
    CHECK(std::find(disabled.begin(), disabled.end(), "cssharp.convars/find") == disabled.end());
}

TEST_CASE("Self-test-only layouts are declared on their own, with no value to derive")
{
    const auto declarations = CoreBindingDeclarations({});
    for (const auto key : { layouts::SchemaSystem, layouts::ConVars, layouts::KeyValues, layouts::GlobalVars })
    {
        CAPTURE(key);
        const auto found = std::find_if(declarations.begin(), declarations.end(), [&](const BindingDeclaration& declaration) {
            return declaration.key == key;
        });
        REQUIRE(found != declarations.end());
        CHECK(found->kind == BindingKind::Layout);
        CHECK(DeriveLayout(key, nullptr) == 0);
        CHECK_FALSE(IsSchemaLayout(key));
    }
    CHECK(IsSchemaLayout(layouts::EntityIdentitySize));
}

TEST_CASE("The report shows pending and not self-tested Layout Bindings to managed")
{
    const auto keys = Keys({ layouts::ConVars });
    const auto report = WithSelfTest(WithLayoutsPending(HealthyReport()), keys, SelfTestOutcome::NotRun);
    const auto json = nlohmann::json::parse(ResolutionReportToJson(report, {}));
    for (const auto& binding : json["bindings"])
    {
        if (binding["key"] == layouts::ConVars) CHECK(binding["status"] == "Unverified");
        if (binding["key"] == layouts::GlobalVars) CHECK(binding["status"] == "Pending");
        if (binding["kind"] == "Layout") CHECK(binding["resolved"] == true);
    }
}

TEST_CASE("Self-test log lines name the layouts, the outcome and why")
{
    const auto keys = Keys({ layouts::GlobalVars });
    CHECK(FormatSelfTest(keys, { SelfTestOutcome::Passed, "ticks 1 -> 2" }) == "Layout self-test passed: CGlobalVars (ticks 1 -> 2)");
    CHECK(FormatSelfTest(keys, { SelfTestOutcome::NotRun, "not checked on Windows" }) ==
          "Layout self-test not run: CGlobalVars (not checked on Windows)");
    CHECK(FormatSelfTest(keys, { SelfTestOutcome::Failed, "no map name" }) ==
          "Layout self-test failed: CGlobalVars (no map name): Engine Features that need it are disabled");
}

// --- Isolation ---

#ifndef _WIN32
TEST_CASE("An isolated check's result comes back from the child")
{
    const auto result = RunIsolated([] {
        return SelfTestResult{ SelfTestOutcome::Passed, "fine" };
    }, milliseconds(5000));
    CHECK(result.outcome == SelfTestOutcome::Passed);
    CHECK(result.detail == "fine");
}

TEST_CASE("An isolated check that crashes fails, and the caller keeps running")
{
    const auto result = RunIsolated([] {
        volatile int* garbage = nullptr;
        *garbage = 1;
        return SelfTestResult{ SelfTestOutcome::Passed, "" };
    }, milliseconds(5000));
    CHECK(result.outcome == SelfTestOutcome::Failed);
    CHECK(result.detail == "crashed with signal 11");
}

TEST_CASE("An isolated check that throws fails")
{
    const auto result = RunIsolated([]() -> SelfTestResult {
        throw std::runtime_error("bad");
    }, milliseconds(5000));
    CHECK(result.outcome == SelfTestOutcome::Failed);
    CHECK(result.detail == "threw bad");
}

TEST_CASE("An isolated check that hangs is killed and did not run")
{
    const auto result = RunIsolated([] {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        return SelfTestResult{ SelfTestOutcome::Passed, "" };
    }, milliseconds(200));
    CHECK(result.outcome == SelfTestOutcome::NotRun);
    CHECK(result.detail == "timed out after 200 ms");
}
#else
TEST_CASE("Windows has no isolation, so no self-test runs")
{
    const auto result = RunIsolated([] {
        return SelfTestResult{ SelfTestOutcome::Passed, "" };
    }, milliseconds(5000));
    CHECK(result.outcome == SelfTestOutcome::NotRun);
    CHECK(result.detail == "not checked on Windows");
}
#endif

// --- Checks ---

namespace {
std::map<std::string, SchemaClassLayout, std::less<>> HealthySchema()
{
    std::map<std::string, SchemaClassLayout, std::less<>> schema;
    for (const auto* name : { "CEntityIdentity", "CEntityInstance", "CBaseEntity", "CPlayerPawnComponent", "CCSPlayerController" })
        schema[name] = { 0x100, { { "m_first", 0x8, 8 }, { "m_second", 0x10, 4 } }, name };
    return schema;
}

SelfTestResult CheckSchemaOver(const std::map<std::string, SchemaClassLayout, std::less<>>& schema, std::int64_t lookupDelta = 0)
{
    return CheckSchemaSystem([&](std::string_view name) -> std::optional<SchemaClassLayout> {
        const auto found = schema.find(name);
        if (found == schema.end()) return std::nullopt;
        return found->second;
    }, [&](std::string_view className, std::string_view field) -> std::optional<std::int64_t> {
        for (const auto& candidate : schema.find(className)->second.fields)
            if (candidate.name == field) return candidate.offset + lookupDelta;
        return std::nullopt;
    });
}
} // namespace

TEST_CASE("Schema system self-test: passes on a sane schema, fails on what a wrong struct layout reads")
{
    CHECK(CheckSchemaOver(HealthySchema()).outcome == SelfTestOutcome::Passed);
    CHECK(CheckSchemaOver(HealthySchema()).detail == "5 classes, 10 fields");

    auto missing = HealthySchema();
    missing.erase("CBaseEntity");
    CHECK(CheckSchemaOver(missing).detail == "CBaseEntity not found");

    auto misnamed = HealthySchema();
    misnamed["CBaseEntity"].name = "\x01garbage";
    CHECK(CheckSchemaOver(misnamed).outcome == SelfTestOutcome::Failed);

    auto huge = HealthySchema();
    huge["CBaseEntity"].size = 0x7FFFFFFF;
    CHECK(CheckSchemaOver(huge).detail == "CBaseEntity has implausible size 2147483647");

    auto outside = HealthySchema();
    outside["CBaseEntity"].fields[1].offset = 0x200;
    CHECK(CheckSchemaOver(outside).outcome == SelfTestOutcome::Failed);

    auto badName = HealthySchema();
    badName["CBaseEntity"].fields[0].name = "m_\xff";
    CHECK(CheckSchemaOver(badName).outcome == SelfTestOutcome::Failed);

    // Our field lookup (the compiled Utl containers) disagrees with the schema.
    CHECK(CheckSchemaOver(HealthySchema(), 4).detail == "CEntityIdentity::m_first is at 8 but our lookup finds 12");
}

namespace {
// An entity system in miniature: two identity chunks of 512 identities each, entities pointing at their identity.
struct FakeEntities
{
    static constexpr std::int64_t kIdentitySize = 0x70;
    static constexpr std::int64_t kHandleOffset = 0x10;
    static constexpr std::int64_t kInstanceIdentity = 0x10;

    std::vector<std::byte> chunk0 = std::vector<std::byte>(512 * kIdentitySize);
    std::vector<std::byte> chunk1 = std::vector<std::byte>(512 * kIdentitySize);
    std::array<const void*, 64> chunks{};
    std::array<std::byte, 0x40> entity{};

    explicit FakeEntities(std::uint32_t index)
    {
        chunks[0] = chunk0.data();
        chunks[1] = chunk1.data();
        auto* identity = (index < 512 ? chunk0.data() : chunk1.data()) + index % 512 * kIdentitySize;
        const void* instance = entity.data();
        std::memcpy(identity, &instance, sizeof(instance));
        const std::uint32_t handle = (7u << 15) | index; // serial number above the index bits
        std::memcpy(identity + kHandleOffset, &handle, sizeof(handle));
        std::memcpy(entity.data() + kInstanceIdentity, &identity, sizeof(identity));
    }
};
} // namespace

TEST_CASE("Entity identity self-test: passes at the right size and handle offset, fails at a wrong one")
{
    FakeEntities entities(515);
    const EntityLayout right{ FakeEntities::kIdentitySize, FakeEntities::kHandleOffset, FakeEntities::kInstanceIdentity };
    CHECK(CheckEntityIdentity(entities.entity.data(), entities.chunks.data(), right).outcome == SelfTestOutcome::Passed);

    auto biggerIdentity = right;
    biggerIdentity.identitySize = 0x78;
    CHECK(CheckEntityIdentity(entities.entity.data(), entities.chunks.data(), biggerIdentity).outcome == SelfTestOutcome::Failed);

    auto movedHandle = right;
    movedHandle.handleOffset = 0x18;
    CHECK(CheckEntityIdentity(entities.entity.data(), entities.chunks.data(), movedHandle).outcome == SelfTestOutcome::Failed);

    auto movedIdentity = right;
    movedIdentity.instanceIdentity = 0x18;
    CHECK(CheckEntityIdentity(entities.entity.data(), entities.chunks.data(), movedIdentity).outcome == SelfTestOutcome::Failed);
}

TEST_CASE("Pawn component self-test: every service points back at its pawn")
{
    constexpr std::int64_t kPawnOffset = 0x38;
    std::array<std::byte, 0x100> pawn{};
    std::array<std::array<std::byte, 0x48>, 2> services{};
    const std::int64_t fields[]{ 0x20, 0x28, 0x30 }; // the last one is null
    for (std::size_t i = 0; i < services.size(); ++i)
    {
        const void* service = services[i].data();
        const void* back = pawn.data();
        std::memcpy(pawn.data() + fields[i], &service, sizeof(service));
        std::memcpy(services[i].data() + kPawnOffset, &back, sizeof(back));
    }

    const auto passed = CheckPawnComponent(pawn.data(), fields, kPawnOffset);
    CHECK(passed.outcome == SelfTestOutcome::Passed);
    CHECK(passed.detail == "2 services point back at their pawn");
    CHECK(CheckPawnComponent(pawn.data(), fields, 0x30).outcome == SelfTestOutcome::Failed);

    const std::int64_t none[]{ 0x30 };
    CHECK(CheckPawnComponent(pawn.data(), none, kPawnOffset).outcome == SelfTestOutcome::NotRun);
}

#ifndef _WIN32
TEST_CASE("VData self-test: the pointer must lead to a VData object")
{
    constexpr std::int64_t kSubclass = 0x10;
    SelfTestWeaponVData vdata;
    SelfTestNotData other;
    std::array<std::byte, 0x40> entity{};

    const void* pointer = &vdata;
    std::memcpy(entity.data() + kSubclass + 8, &pointer, sizeof(pointer));
    CHECK(CheckSubclassVData(entity.data(), kSubclass, 8).outcome == SelfTestOutcome::Passed);
    CHECK(CheckSubclassVData(entity.data(), kSubclass, 8).detail == "VData is a 19SelfTestWeaponVData");

    pointer = &other;
    std::memcpy(entity.data() + kSubclass + 8, &pointer, sizeof(pointer));
    CHECK(CheckSubclassVData(entity.data(), kSubclass, 8).outcome == SelfTestOutcome::Failed);

    // Nothing at the offset: no VData to check.
    CHECK(CheckSubclassVData(entity.data(), kSubclass, 0x20).outcome == SelfTestOutcome::NotRun);
}
#endif

TEST_CASE("CGlobalVars self-test: ticking, curtime, max clients and map name must look like a running server")
{
    const GlobalVarsSample first{ 640, 10.0f, 64, nullptr };
    const GlobalVarsSample later{ 641, 10.015625f, 64, "de_dust2" };
    CHECK(CheckGlobalVars(first, later).outcome == SelfTestOutcome::Passed);

    CHECK(CheckGlobalVars(first, { 640, 10.0f, 64, "de_dust2" }).outcome == SelfTestOutcome::Failed); // no tick
    CHECK(CheckGlobalVars(first, { 641, 9.0f, 64, "de_dust2" }).outcome == SelfTestOutcome::Failed); // backwards
    CHECK(CheckGlobalVars(first, { 641, 1e9f, 64, "de_dust2" }).outcome == SelfTestOutcome::Failed); // not the tick's time
    CHECK(CheckGlobalVars(first, { 641, 10.015625f, 0, "de_dust2" }).outcome == SelfTestOutcome::Failed);
    CHECK(CheckGlobalVars(first, { 641, 10.015625f, 64, "\x01\x02" }).outcome == SelfTestOutcome::Failed);
    CHECK(CheckGlobalVars(first, { 641, 10.015625f, 64, nullptr }).outcome == SelfTestOutcome::Failed);
}

TEST_CASE("ConVarData self-test: known cvars read back their name, type and default; ours fits the engine's allocation")
{
    constexpr std::size_t kHeader = 0x50;
    const ConVarSample cheats{ "sv_cheats", true, "sv_cheats", 0, 0, kHeader + 8 };
    const ConVarSample timescale{ "host_timescale", true, "host_timescale", 7, 0x3F800000, 0 };
    const ConVarSample healthy[]{ cheats, timescale };
    const auto passed = CheckConVarData(healthy, kHeader);
    CHECK(passed.outcome == SelfTestOutcome::Passed);
    CHECK(passed.detail == "sv_cheats (88 bytes allocated), host_timescale");

    auto wrongName = timescale;
    wrongName.readName = "sv_cheats";
    auto wrongType = timescale;
    wrongType.type = 3;
    auto wrongDefault = timescale;
    wrongDefault.defaultBits = 0x40000000;
    auto smallAllocation = cheats;
    smallAllocation.allocatedSize = kHeader;
    for (const auto& wrong : { wrongName, wrongType, wrongDefault, smallAllocation })
    {
        const ConVarSample samples[]{ wrong };
        CHECK(CheckConVarData(samples, kHeader).outcome == SelfTestOutcome::Failed);
    }

    // Only the bytes of the type's value count (the rest of the value union is whatever the engine left there).
    auto wideDefault = cheats;
    wideDefault.defaultBits = 0xABCDEF00;
    const ConVarSample wide[]{ wideDefault };
    CHECK(CheckConVarData(wide, kHeader).outcome == SelfTestOutcome::Passed);

    const ConVarSample none[]{ { "sv_cheats", false } };
    CHECK(CheckConVarData(none, kHeader).outcome == SelfTestOutcome::NotRun);
}

TEST_CASE("KeyValues3 self-test: what we build, the engine saves and loads back the same")
{
    KeyValues3Sample sample;
    CHECK(CheckKeyValues3(sample).outcome == SelfTestOutcome::NotRun);

    sample.entryPoints = true;
    sample.saved = true;
    sample.json = R"({"cssharp_int": 1234567, "cssharp_string": "cssharp"})";
    sample.loaded = true;
    sample.readInt = kKeyValues3Int;
    sample.readString = std::string(kKeyValues3String);
    CHECK(CheckKeyValues3(sample).outcome == SelfTestOutcome::Passed);

    auto unsaved = sample;
    unsaved.saved = false;
    auto garbled = sample;
    garbled.json = R"({"cssharp_int": 0})";
    auto misread = sample;
    misread.readInt = 0;
    for (const auto& wrong : { unsaved, garbled, misread })
        CHECK(CheckKeyValues3(wrong).outcome == SelfTestOutcome::Failed);
}
