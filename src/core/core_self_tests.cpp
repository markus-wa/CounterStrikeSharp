#include "core/core_self_tests.h"

#include <public/entity2/entityinstance.h>
#include <public/entity2/entitysystem.h>
#include <tier0/convar.h>
#include <tier0/icvar.h>
#include <tier0/keyvalues3.h>
#include <tier0/memalloc.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "core/core_bindings.h"
#include "core/globals.h"
#include "core/log.h"
#include "schema.h"

namespace counterstrikesharp::bindings {
namespace {

// Long enough for a fork of the whole server on a loaded machine; the game thread waits for it once per self-test.
constexpr std::chrono::milliseconds kTimeout{ 5000 };

constexpr std::string_view kConVarKeys[]{ layouts::ConVars };
constexpr std::string_view kKeyValuesKeys[]{ layouts::KeyValues };
constexpr std::string_view kIdentityKeys[]{ layouts::EntityIdentitySize, layouts::EntityIdentityHandle };
constexpr std::string_view kPawnKeys[]{ layouts::PawnComponentPawn };
constexpr std::string_view kVDataKeys[]{ layouts::SubclassVData };
constexpr std::string_view kGlobalVarsKeys[]{ layouts::GlobalVars };

#ifndef _WIN32
bool IsPending(std::string_view key)
{
    const auto* binding = CoreResolutionReport().Find(key);
    return binding != nullptr && binding->status == BindingStatus::Pending;
}

void RunLate(std::span<const std::string_view> keys, const std::function<SelfTestResult()>& check)
{
    ApplyCoreSelfTest(keys, RunCoreSelfTest(keys, check));
}

template <typename T> T Read(const void* base, std::int64_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const std::byte*>(base) + offset, sizeof(T));
    return value;
}

// Itanium C++ ABI: the mangled name of an object's dynamic class, from its vtable's type_info (slot -1). Valid for any
// live polymorphic object, whatever the game's layouts.
std::string_view DynamicClassName(const void* object)
{
    const auto* const* vtable = Read<const void* const*>(object, 0);
    return Read<const char*>(vtable[-1], sizeof(void*));
}

std::optional<std::int64_t> SchemaOffset(const char* className, const char* field)
{
    const auto key = schema::FindField(className, field);
    if (!key) return std::nullopt;
    return key->offset;
}

void RunIdentitySelfTest(CEntityInstance* entity)
{
    const auto identitySize = GetBindingOffset(layouts::EntityIdentitySize);
    const auto handleOffset = GetBindingOffset(layouts::EntityIdentityHandle);
    const auto instanceIdentity = GetBindingOffset(kInstanceIdentityKey);
    if (!identitySize || !handleOffset || !instanceIdentity || globals::entitySystem == nullptr) return;
    // Reads inside the live entity and its identity only; the chunk array is checked in the child.
    const auto* identity = Read<const void*>(entity, *instanceIdentity);
    if (identity == nullptr) return;
    const auto index = Read<std::uint32_t>(identity, *handleOffset) & kEntityHandleIndexMask;
    if (index % kIdentitiesPerChunk == 0) return; // the first entity of a chunk would not show the identity size
    const auto* chunks = reinterpret_cast<const void* const*>(globals::entitySystem->m_EntityList.m_pIdentityChunks);
    const EntityLayout layout{ .identitySize = *identitySize, .handleOffset = *handleOffset, .instanceIdentity = *instanceIdentity };
    RunLate(kIdentityKeys, [=] {
        return CheckEntityIdentity(entity, chunks, layout);
    });
}

void RunPawnSelfTest(CEntityInstance* entity)
{
    if (DynamicClassName(entity) != "13CCSPlayerPawn") return;
    const auto pawnOffset = GetBindingOffset(layouts::PawnComponentPawn);
    if (!pawnOffset) return;
    std::vector<std::int64_t> serviceFields;
    for (const auto* field :
         { "m_pMovementServices", "m_pWeaponServices", "m_pItemServices", "m_pCameraServices", "m_pUseServices", "m_pWaterServices" })
        if (const auto offset = SchemaOffset("CBasePlayerPawn", field)) serviceFields.push_back(*offset);
    // Only once the pawn has its services (pointer reads inside the pawn).
    if (std::none_of(serviceFields.begin(), serviceFields.end(), [&](std::int64_t field) {
        return Read<const void*>(entity, field) != nullptr;
    }))
        return;
    RunLate(kPawnKeys, [=] {
        return CheckPawnComponent(entity, serviceFields, *pawnOffset);
    });
}

void RunVDataSelfTest(CEntityInstance* entity)
{
    const auto vdataOffset = GetBindingOffset(layouts::SubclassVData);
    const auto subclassField = SchemaOffset("CBaseEntity", "m_nSubclassID");
    if (!vdataOffset || !subclassField) return;
    // Only on an entity with VData (a pointer read inside the entity).
    if (Read<const void*>(entity, *subclassField + *vdataOffset) == nullptr) return;
    RunLate(kVDataKeys, [=] {
        return CheckSubclassVData(entity, *subclassField, *vdataOffset);
    });
}

// The first simulating frame's sample (in-object reads only: the map name is read in the child).
std::optional<GlobalVarsSample> firstGlobals;
int framesWithoutTick = 0;

GlobalVarsSample SampleGlobals(const CGlobalVars& globals, bool withMapName)
{
    return { globals.tickcount, globals.curtime, globals.maxClients, withMapName ? globals.mapname.ToCStr() : nullptr };
}

using SaveKV3AsJSONFn = bool (*)(const KeyValues3*, CUtlString*, CUtlString*);
using LoadKV3FromJSONFn = bool (*)(KeyValues3*, CUtlString*, const char*, const char*, unsigned int);

SelfTestResult CheckEngineKeyValues3(SaveKV3AsJSONFn save, LoadKV3FromJSONFn load)
{
    KeyValues3Sample sample;
    sample.entryPoints = save != nullptr && load != nullptr;
    if (!sample.entryPoints) return CheckKeyValues3(sample);
    KeyValues3 ours;
    ours.SetMemberInt("cssharp_int", static_cast<int32>(kKeyValues3Int));
    ours.SetMemberString("cssharp_string", kKeyValues3String.data());
    CUtlString error;
    CUtlString json;
    sample.saved = save(&ours, &error, &json);
    sample.json = json.Get();
    if (sample.saved)
    {
        KeyValues3 loaded;
        sample.loaded = load(&loaded, &error, json.Get(), "cssharp", 0);
        sample.readInt = loaded.GetMemberInt("cssharp_int");
        sample.readString = loaded.GetMemberString("cssharp_string");
    }
    return CheckKeyValues3(sample);
}

SelfTestResult CheckEngineConVarData(ICvar* cvar)
{
    std::vector<ConVarSample> samples;
    for (const auto& known : KnownConVars())
    {
        ConVarSample sample;
        sample.name = known.name;
        const auto ref = cvar->FindConVar(std::string(known.name).c_str());
        sample.found = ref.IsValidRef();
        auto* data = sample.found ? cvar->GetConVarData(ref) : nullptr;
        if (data != nullptr)
        {
            sample.readName = data->GetName();
            sample.type = static_cast<int>(data->GetType());
            if (data->HasDefaultValue()) std::memcpy(&sample.defaultBits, data->DefaultValue(), sizeof(sample.defaultBits));
            sample.allocatedSize = g_pMemAlloc->GetSize(data);
        }
        sample.found = data != nullptr;
        samples.push_back(sample);
    }
    // Our offset of the values: they are ConVarData's last member, sized for every splitscreen slot.
    return CheckConVarData(samples, sizeof(ConVarData) - sizeof(CVValue_t) * MAX_SPLITSCREEN_CLIENTS);
}
#endif

} // namespace

SelfTestOutcome RunCoreSelfTest(std::span<const std::string_view> keys, const std::function<SelfTestResult()>& check)
{
    auto result = RunIsolated(check, kTimeout);
    if (const char* forced = std::getenv("CSSHARP_FAIL_SELF_TEST");
        forced != nullptr && std::find(keys.begin(), keys.end(), forced) != keys.end())
        result = { SelfTestOutcome::Failed, "forced by CSSHARP_FAIL_SELF_TEST; " + result.detail };
    if (result.outcome == SelfTestOutcome::Failed) CSSHARP_CORE_WARN("{}", FormatSelfTest(keys, result));
    else
        CSSHARP_CORE_INFO("{}", FormatSelfTest(keys, result));
    return result.outcome;
}

void RunBootSelfTests(ICvar* cvar)
{
#ifdef _WIN32
    (void)cvar;
    const SelfTestResult notChecked{ SelfTestOutcome::NotRun, "not checked on Windows" };
    for (const auto keys : { std::span<const std::string_view>(kConVarKeys), std::span<const std::string_view>(kKeyValuesKeys),
                             std::span<const std::string_view>(kIdentityKeys), std::span<const std::string_view>(kPawnKeys),
                             std::span<const std::string_view>(kVDataKeys), std::span<const std::string_view>(kGlobalVarsKeys) })
    {
        CSSHARP_CORE_INFO("{}", FormatSelfTest(keys, notChecked));
        ApplyCoreSelfTest(keys, notChecked.outcome);
    }
#else
    firstGlobals.reset();
    framesWithoutTick = 0;

    const auto notRunWithout = [](std::span<const std::string_view> keys, std::string_view feature) {
        const SelfTestResult notRun{ SelfTestOutcome::NotRun, std::string(feature) + " is disabled" };
        CSSHARP_CORE_INFO("{}", FormatSelfTest(keys, notRun));
        ApplyCoreSelfTest(keys, notRun.outcome);
    };

    if (IsEngineFeatureAvailable(features::ConVarFind))
        RunLate(kConVarKeys, [cvar] {
            return CheckEngineConVarData(cvar);
        });
    else
        notRunWithout(kConVarKeys, features::ConVarFind);

    // The entity self-tests run on spawned entities, which the core only sees through its entity listener.
    if (!IsEngineFeatureAvailable(features::EntityLifecycleEvents))
        for (const auto keys : { std::span<const std::string_view>(kIdentityKeys), std::span<const std::string_view>(kPawnKeys),
                                 std::span<const std::string_view>(kVDataKeys) })
            notRunWithout(keys, features::EntityLifecycleEvents);

    // Not tier0 imports (eng/tier0/link-guard.sh): the engine's entry points, looked up in the loaded libtier0.so as the
    // tier0 shim does (the core has no NEEDED entry on it, so RTLD_DEFAULT need not see it).
    void* tier0 = dlopen("libtier0.so", RTLD_NOW | RTLD_NOLOAD);
    const auto save = reinterpret_cast<SaveKV3AsJSONFn>(tier0 ? dlsym(tier0, "_Z13SaveKV3AsJSONPK10KeyValues3P10CUtlStringS3_") : nullptr);
    const auto load =
        reinterpret_cast<LoadKV3FromJSONFn>(tier0 ? dlsym(tier0, "_Z15LoadKV3FromJSONP10KeyValues3P10CUtlStringPKcS4_j") : nullptr);
    if (tier0 != nullptr) dlclose(tier0); // drops our NOLOAD reference only; the engine keeps libtier0.so loaded
    RunLate(kKeyValuesKeys, [save, load] {
        return CheckEngineKeyValues3(save, load);
    });
#endif
}

void RunEntitySelfTests(CEntityInstance* entity)
{
#ifdef _WIN32
    (void)entity;
#else
    if (entity == nullptr) return;
    if (IsPending(layouts::EntityIdentitySize) || IsPending(layouts::EntityIdentityHandle)) RunIdentitySelfTest(entity);
    if (IsPending(layouts::PawnComponentPawn)) RunPawnSelfTest(entity);
    if (IsPending(layouts::SubclassVData)) RunVDataSelfTest(entity);
#endif
}

void RunFrameSelfTests(bool simulating)
{
#ifdef _WIN32
    (void)simulating;
#else
    if (!simulating || !IsPending(layouts::GlobalVars)) return;
    const auto* globalVars = globals::getGlobalVars();
    if (globalVars == nullptr) return;
    if (!firstGlobals)
    {
        firstGlobals = SampleGlobals(*globalVars, false);
        return;
    }
    // The tick advances every simulating frame; a frame budget, not a wait, so a stuck tick count fails the self-test.
    if (globalVars->tickcount == firstGlobals->tickCount && ++framesWithoutTick < 64) return;
    const auto first = *firstGlobals;
    RunLate(kGlobalVarsKeys, [first, globalVars] {
        return CheckGlobalVars(first, SampleGlobals(*globalVars, true));
    });
#endif
}

} // namespace counterstrikesharp::bindings
