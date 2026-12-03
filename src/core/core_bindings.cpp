#include "core/core_bindings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "core/compiled_slots.h"
#include "core/core_gamedata.h"
#include "core/coreconfig.h"
#include "core/core_self_tests.h"
#include "core/gameconfig.h"
#include "core/globals.h"
#include "core/log.h"
#include "core/memory.h"
#include "core/memory_module.h"
#include "core/signature.h"
#include "core/utils.h"
#include "schema.h"
#include "scripting/callback_manager.h"

namespace counterstrikesharp::bindings {
namespace {

// Every report of this process, the current one last. One a Layout self-test replaced stays alive, so a reference
// another thread took from CoreResolutionReport stays valid (one more per self-test and per load).
std::deque<ResolutionReport> reports(1);
std::atomic<const ResolutionReport*> current{ &reports.back() };

const ResolutionReport& Current() { return *current.load(std::memory_order_acquire); }

void Publish(ResolutionReport report)
{
    reports.push_back(std::move(report));
    current.store(&reports.back(), std::memory_order_release);
}

#ifdef _WIN32
constexpr Platform kPlatform = Platform::Windows;
#else
constexpr Platform kPlatform = Platform::Linux;
#endif

// The resolver seam (ADR-0004): the only place core Bindings are located. Swap the adapter here. Heal follows the
// operator's HealEnabled setting.
const IBindingResolver& Resolver()
{
    static const std::unique_ptr<IBindingResolver> resolver =
        std::make_unique<BuiltinResolver>(kPlatform, ResolverOptions{ globals::coreConfig->HealEnabled });
    return *resolver;
}

ModuleImage ImageOf(modules::CModule* module)
{
    ModuleImage image;
    for (const auto& segment : module->GetSegments())
    {
        image.segments.push_back({ segment.address, segment.bytes.data(), segment.bytes.size() });
    }
    image.findSymbol = [module](std::string_view name) {
        return reinterpret_cast<std::uintptr_t>(module->FindSymbol(std::string(name)));
    };
    image.findVirtualTable = [module](std::string_view name) {
        return module->LookupVirtualTable(std::string(name));
    };
#ifndef _WIN32
    // A slot as the loader relocated it, not as it is now: Metamod patches ISource2Server::Init in place while plugins
    // load, and hooks (ours, other plugins') replace the slots they hook.
    image.readVtableSlot = [module](std::uintptr_t vtable, std::size_t index) {
        return module->Relocations().At(vtable + index * sizeof(void*));
    };
    image.pureVirtual = reinterpret_cast<std::uintptr_t>(dlsym(RTLD_DEFAULT, "__cxa_pure_virtual"));
    image.deletedVirtual = reinterpret_cast<std::uintptr_t>(dlsym(RTLD_DEFAULT, "__cxa_deleted_virtual"));
#endif
    return image;
}

void AddModule(ModuleImages& images, const char* library, modules::CModule* module)
{
    if (module == nullptr) return;
    images.emplace(library, ImageOf(module));
}

// Schema fields live in the server module's schema type scope.
SchemaFieldLookup FindServerSchemaField(std::string_view className, std::string_view fieldName)
{
    const std::string classString(className);
    const std::string fieldString(fieldName);
    const auto lookup = schema::LookupField(classString.c_str(), hash_32_fnv1a_const(classString.c_str()), fieldString.c_str(),
                                            hash_32_fnv1a_const(fieldString.c_str()));
    if (lookup.status != SchemaFieldStatus::Found) return { lookup.status };
    return { SchemaFieldStatus::Found, lookup.key.offset };
}

// Schema classes for Layout Checks, from the same scope.
std::optional<SchemaClassLayout> FindServerSchemaClass(std::string_view className)
{
    auto* scope = globals::schemaSystem->FindTypeScopeForModule(MODULE_PREFIX "server" MODULE_EXT);
    if (scope == nullptr) return std::nullopt;
    const auto* info = scope->FindDeclaredClass(std::string(className).c_str()).Get();
    if (info == nullptr) return std::nullopt;

    SchemaClassLayout layout{ info->m_nSizeOf, {}, info->m_pName ? info->m_pName : "" };
    for (int i = 0; i < info->m_nNumFields; ++i)
    {
        const auto& field = info->m_pFields[i];
        int size = 0;
        uint8 alignment = 0;
        if (field.m_pType == nullptr || !field.m_pType->GetSizeAndAlignment(size, alignment)) size = 0;
        SchemaClassLayout::Field derived;
        derived.name = field.m_pName;
        derived.offset = field.m_nSingleInheritanceOffset;
        derived.size = size;
        layout.fields.push_back(std::move(derived));
    }
    return layout;
}

} // namespace

BuildIdentity ReadBuildIdentity()
{
    std::ifstream stream(utils::GameDirectory() + "/steam.inf");
    std::stringstream contents;
    if (stream) contents << stream.rdbuf();
    return ParseBuildIdentity(contents.str());
}

void ResolveCoreBindings()
{
    const auto start = std::chrono::steady_clock::now();
    // Same library names as CGameConfig::GetModule.
    ModuleImages images;
    AddModule(images, "engine", modules::engine);
    AddModule(images, "server", modules::server);
    AddModule(images, "vscript", modules::vscript);
    AddModule(images, "tier0", modules::tier0);
    // The schema system self-test first: resolution reads the schema the same way. If it fails, nothing reads the
    // schema (SchemaField Bindings and the Layouts derived from it fail with LayoutMismatch, schema::LookupField refuses).
    const std::string_view schemaKeys[]{ layouts::SchemaSystem };
    const auto schemaOutcome = RunCoreSelfTest(schemaKeys, [] {
        return CheckSchemaSystem(FindServerSchemaClass,
                                 [](std::string_view className, std::string_view field) -> std::optional<std::int64_t> {
            const auto lookup = FindServerSchemaField(className, field);
            if (lookup.status != SchemaFieldStatus::Found) return std::nullopt;
            return lookup.offset;
        });
    });
    if (const auto server = images.find("server"); server != images.end() && schemaOutcome != SelfTestOutcome::Failed)
    {
        server->second.findSchemaField = FindServerSchemaField;
        server->second.findSchemaClass = FindServerSchemaClass;
    }

    // Every core Gamedata key, including those only managed code consumes (managed declares their Engine Features).
    const auto& gamedata = globals::gameConfig->GetGamedata();
    auto declarations = CoreBindingDeclarations(gamedata);
    // Compiled direct calls cannot follow a Heal: their Slot Bindings must verify at the compiled index.
    for (auto& declaration : declarations)
        for (const auto& compiled : CompiledSlots())
            if (declaration.kind == BindingKind::Slot && declaration.key == compiled.key) declaration.compiledIndex = compiled.index;
    const auto resolved = Resolver().Resolve(ReadBuildIdentity().Label(), gamedata, images, declarations);
    // Feature-level Kill Switches are Gamedata policy, not resolution: they join the report outside the resolver seam.
    const auto& forceEnabled = globals::coreConfig->ForceEnableEngineFeatures;
    Publish(WithSelfTest(WithLayoutsPending(ResolutionReport(resolved.BuildId(), resolved.Bindings(), resolved.HealEnabled(),
                                                             ForceEnable(CoreGamedata().provenance.killSwitches, forceEnabled))),
                         schemaKeys, schemaOutcome));
    const auto& coreReport = Current();
    for (const auto& warning : FormatForceEnableWarnings(coreReport.KillSwitches(), forceEnabled))
        CSSHARP_CORE_WARN("{}", warning);
    // Boot cost of resolving (signature scans, RTTI lookups, Vtable Checks), so a slow boot can be told apart.
    const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
    const auto slotBindings = std::count_if(coreReport.Bindings().begin(), coreReport.Bindings().end(), [](const BindingResult& binding) {
        return binding.kind == BindingKind::Slot;
    });
    CSSHARP_CORE_INFO("Resolution took {:.1f} ms for {} Bindings ({} Slot Bindings)", elapsed.count(), coreReport.Bindings().size(),
                      slotBindings);

    const auto summary = FormatBindingSummary(coreReport);
    const bool anyFailed = std::any_of(coreReport.Bindings().begin(), coreReport.Bindings().end(), [](const BindingResult& binding) {
        return !binding.Resolved();
    });
    // Same severity as the managed startup report: a failed Binding disables Engine Features, CounterStrikeSharp keeps running.
    if (anyFailed) CSSHARP_CORE_WARN("{}", summary);
    else
        CSSHARP_CORE_INFO("{}", summary);
    // A Heal keeps the Engine Feature available, but the server runs on a location Gamedata does not state.
    for (const auto& heal : FormatHeals(coreReport))
        CSSHARP_CORE_WARN("{}", heal);
    for (const auto& warning : FormatVtableSizeWarnings(coreReport))
        CSSHARP_CORE_WARN("{}", warning);
}

const ResolutionReport& CoreResolutionReport() { return Current(); }

void ApplyCoreSelfTest(std::span<const std::string_view> keys, SelfTestOutcome outcome)
{
    Publish(WithSelfTest(Current(), keys, outcome));
    static ScriptCallback* const changed = globals::callbackManager.CreateCallback("OnResolutionReportChanged");
    changed->ScriptContext().Reset();
    changed->Execute();
}

bool IsEngineFeatureAvailable(std::string_view feature)
{
    const auto* declaration = FindNativeEngineFeature(feature);
    return declaration != nullptr && EvaluateEngineFeature(Current(), *declaration).available;
}

void* GetBindingAddress(std::string_view key)
{
    const auto* binding = Current().Find(key);
    if (binding == nullptr || !binding->Resolved()) return nullptr;
    return reinterpret_cast<void*>(binding->address);
}

std::optional<std::int64_t> GetBindingOffset(std::string_view key)
{
    const auto* binding = Current().Find(key);
    if (binding == nullptr || !binding->Resolved() ||
        (binding->kind != BindingKind::Offset && binding->kind != BindingKind::SchemaField && binding->kind != BindingKind::Layout))
        return std::nullopt;
    return binding->offset;
}

std::optional<int> GetBindingSlot(std::string_view key) { return SlotIndexOf(Current(), key); }

SignatureScan ScanModuleSignature(const char* moduleName, std::string_view signature)
{
    auto* module = modules::GetModuleByName(moduleName);
    if (module == nullptr)
    {
        SignatureScan scan;
        scan.validPattern = !ParseSignature(signature).empty();
        return scan;
    }
    return ScanSignature(ImageOf(module), signature);
}

bool ShouldRegisterHooks(std::string_view feature, std::string_view what)
{
    const auto* declaration = FindNativeEngineFeature(feature);
    if (declaration == nullptr)
    {
        CSSHARP_CORE_ERROR("Engine Feature {} is not declared, not registering {}", feature, what);
        return false;
    }

    const auto& report = Current();
    if (EvaluateEngineFeature(report, *declaration).available) return true;

    // Not a report: the failed Binding is already in the boot summary line and the startup report.
    CSSHARP_CORE_DEBUG("{}, not registering {}", DescribeUnavailable(report, *declaration), what);
    return false;
}

std::string DescribeUnavailable(std::string_view feature)
{
    const auto* declaration = FindNativeEngineFeature(feature);
    if (declaration == nullptr) return "Engine Feature " + std::string(feature) + " is not declared";
    return bindings::DescribeUnavailable(Current(), *declaration);
}

} // namespace counterstrikesharp::bindings
