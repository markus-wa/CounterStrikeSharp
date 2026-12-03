#pragma once

// Layout self-tests (GLOSSARY.md "Layout Check", ADR-0007): each confirms the engine struct layout behind one or more
// Layout Bindings by reading live engine data through it. A failed self-test fails its Layout Bindings with
// LayoutMismatch, so spec A's fail-soft path disables only the Engine Features that declare them; one that cannot run
// leaves them unverified (in use, reported "not self-tested"), never failed. Checks that need a running game report late:
// their Bindings are pending until then.
//
// Every check runs in a forked child (RunIsolated): a check that reads through a wrong layout may follow a garbage
// pointer, and that must fail the self-test, not crash the server. Pure: checks read the memory they are given, so
// tests/native drives them with fake objects laid out right and wrong; core/core_self_tests.h feeds them the engine's.

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/binding_resolver.h"
#include "core/layouts.h"

namespace counterstrikesharp::bindings {

enum class SelfTestOutcome : std::uint8_t
{
    Passed,
    Failed,
    NotRun, // the check could not run (no process isolation on this platform, no engine data, timed out)
};

struct SelfTestResult
{
    SelfTestOutcome outcome = SelfTestOutcome::NotRun;
    std::string detail; // what was checked, or why it failed or did not run
};

// --- The report ---

// Every resolved Layout Binding as pending: in use, its self-test not run yet.
ResolutionReport WithLayoutsPending(const ResolutionReport& report);

// The report with a self-test's outcome on its Layout Bindings: passed -> resolved, failed -> failed with LayoutMismatch,
// not run -> unverified. A Binding that already failed stays failed. A failed schema system self-test
// (layouts::SchemaSystem) also fails every SchemaField Binding and every Layout Binding read from the schema with
// LayoutMismatch, failed already or not: their values come from the schema it found broken.
ResolutionReport WithSelfTest(const ResolutionReport& report, std::span<const std::string_view> keys, SelfTestOutcome outcome);

// One log line, e.g. "Layout self-test passed: CPlayerPawnComponent::m_pPawn (6 services of pawn 0x... point back at it)",
// "Layout self-test failed: CGlobalVars (curtime 3.5 is not tick 1024 / 64): Engine Features that need it are disabled",
// "Layout self-test not run: ConVarData (not checked on Windows)".
std::string FormatSelfTest(std::span<const std::string_view> keys, const SelfTestResult& result);

// --- Isolation ---

// Runs check in a forked child and returns its result. A child that crashes fails the self-test; one that runs past
// timeout is killed and the self-test did not run, as on Windows (no fork). Blocks the caller until then.
// shortcut: fork in a multithreaded server; a child that needs a lock another thread held at the fork (e.g. malloc)
// hangs until the timeout (not run, never failed). Upgrade to vm-read probes if live runs show timeouts.
// shortcut: no fork on Windows, so nothing is self-tested there; upgrade with SEH-guarded reads if Windows matters.
SelfTestResult RunIsolated(const std::function<SelfTestResult()>& check, std::chrono::milliseconds timeout);

// --- Checks (read the memory they are given; run them through RunIsolated) ---

// The schema system: each of the classes the core relies on is found under its own name, with a plausible size, and
// every own field has an identifier name, an offset and size inside the class, and is found again through findField
// (our field lookup, which caches through the compiled Utl containers) at the same offset.
SelfTestResult
CheckSchemaSystem(const SchemaClassFinder& findClass,
                  const std::function<std::optional<std::int64_t>(std::string_view className, std::string_view field)>& findField);

// The entity identity layout, on one live entity whose index is not a multiple of 512 (index 0 would not show the
// stride): the identity it points at (instanceIdentity, a schema field) points back at it, and sits in its chunk of
// identityChunks at its handle's index times the identity size.
struct EntityLayout
{
    std::int64_t identitySize = 0;
    std::int64_t handleOffset = 0;
    std::int64_t instanceIdentity = 0;
};
SelfTestResult CheckEntityIdentity(const void* instance, const void* const* identityChunks, const EntityLayout& layout);

// CPlayerPawnComponent's pawn pointer, on one live pawn: each of its services (pointers at serviceFields, schema fields;
// null ones skipped) points back at the pawn at pawnOffset.
SelfTestResult CheckPawnComponent(const void* pawn, std::span<const std::int64_t> serviceFields, std::int64_t pawnOffset);

// The VData pointer, on one live entity with VData: the object at subclassField + vdataOffset is a VData object (its
// vtable's RTTI class name ends in "VData"; Itanium C++ ABI, Linux).
SelfTestResult CheckSubclassVData(const void* entity, std::int64_t subclassField, std::int64_t vdataOffset);

// CGlobalVars, read through the compiled layout on two simulating frames.
struct GlobalVarsSample
{
    int tickCount = 0;
    float curTime = 0;
    int maxClients = 0;
    const char* mapName = nullptr;
};
// The tick count advances, the current time is monotonic and is the tick count's (CS2 ticks at a fixed 1/64 s), max
// clients is plausible and the map name a short printable name.
SelfTestResult CheckGlobalVars(const GlobalVarsSample& first, const GlobalVarsSample& later);

// ConVarData, read through the compiled layout from a cvar the engine registered.
struct ConVarSample
{
    std::string_view name; // the cvar looked up
    bool found = false;
    const char* readName = nullptr; // its name, read back
    int type = -1; // EConVarType
    std::uint64_t defaultBits = 0; // the first 8 bytes of its default value (0 if it has none)
    std::size_t allocatedSize = 0; // the allocator's size of the engine's ConVarData (0 if unknown)
};
// The cvars it checks (looked up by the caller), with their type and default value, stable since CS2's release.
struct KnownConVar
{
    std::string_view name;
    int type; // EConVarType
    std::uint64_t defaultBits; // the default value's bytes, zero-extended
    std::size_t valueSize; // bytes of one value of the type
};
std::span<const KnownConVar> KnownConVars();
// Each known cvar that was found reads back its name, type and default value, and its allocation holds our ConVarData
// header plus one value (headerSize: our offset of the values). Not run when none was found.
SelfTestResult CheckConVarData(std::span<const ConVarSample> samples, std::size_t headerSize);

// KeyValues3: values set through the compiled layout and serialised by the engine (json), then parsed back by the engine
// and read through the compiled layout.
struct KeyValues3Sample
{
    bool entryPoints = false; // the engine's SaveKV3AsJSON and LoadKV3FromJSON were found
    bool saved = false;
    std::string json;
    bool loaded = false;
    std::int64_t readInt = 0;
    std::string readString;
};
inline constexpr std::int64_t kKeyValues3Int = 1234567;
inline constexpr std::string_view kKeyValues3String = "cssharp";
SelfTestResult CheckKeyValues3(const KeyValues3Sample& sample);

} // namespace counterstrikesharp::bindings
