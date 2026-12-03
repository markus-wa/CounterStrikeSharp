#include "core/self_tests.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <iterator>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace counterstrikesharp::bindings {
namespace {

SelfTestResult Passed(std::string detail) { return { SelfTestOutcome::Passed, std::move(detail) }; }
SelfTestResult Failed(std::string detail) { return { SelfTestOutcome::Failed, std::move(detail) }; }
SelfTestResult NotRun(std::string detail) { return { SelfTestOutcome::NotRun, std::move(detail) }; }

std::string Hex(const void* pointer)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%p", pointer);
    return text;
}

template <typename T> T Read(const void* base, std::int64_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const std::byte*>(base) + offset, sizeof(T));
    return value;
}

bool IsIdentifier(std::string_view name)
{
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    });
}

ResolutionReport WithBindings(const ResolutionReport& report, std::vector<BindingResult> bindings)
{
    return ResolutionReport(report.BuildId(), std::move(bindings), report.HealEnabled(), report.KillSwitches());
}

BindingResult FailedLayout(BindingResult binding)
{
    binding.status = BindingStatus::Failed;
    binding.reason = FailureReason::LayoutMismatch;
    return binding;
}

// The classes the core reads through the schema (entity lookups, pawns, players): the schema system must describe them.
constexpr std::string_view kSchemaClasses[]{ "CEntityIdentity", "CEntityInstance", "CBaseEntity", "CPlayerPawnComponent",
                                             "CCSPlayerController" };
constexpr std::int64_t kMaxClassSize = 0x100000;

constexpr std::int64_t kEntityHandleIndexMask = 0x7FFF;
constexpr std::int64_t kIdentitiesPerChunk = 512;
constexpr int kTicksPerSecond = 64; // CS2's fixed tick interval is 1/64 s

} // namespace

ResolutionReport WithLayoutsPending(const ResolutionReport& report)
{
    auto bindings = report.Bindings();
    for (auto& binding : bindings)
        if (binding.kind == BindingKind::Layout && binding.status == BindingStatus::Resolved) binding.status = BindingStatus::Pending;
    return WithBindings(report, std::move(bindings));
}

ResolutionReport WithSelfTest(const ResolutionReport& report, std::span<const std::string_view> keys, SelfTestOutcome outcome)
{
    const bool schemaFailed =
        outcome == SelfTestOutcome::Failed && std::find(keys.begin(), keys.end(), layouts::SchemaSystem) != keys.end();
    auto bindings = report.Bindings();
    for (auto& binding : bindings)
    {
        if (schemaFailed && (binding.kind == BindingKind::SchemaField || IsSchemaLayout(binding.key)))
        {
            binding = FailedLayout(std::move(binding));
            continue;
        }
        if (!binding.Resolved()) continue;
        if (binding.kind != BindingKind::Layout || std::find(keys.begin(), keys.end(), binding.key) == keys.end()) continue;
        switch (outcome)
        {
            case SelfTestOutcome::Passed:
                binding.status = BindingStatus::Resolved;
                break;
            case SelfTestOutcome::Failed:
                binding = FailedLayout(std::move(binding));
                break;
            case SelfTestOutcome::NotRun:
                binding.status = BindingStatus::Unverified;
                break;
        }
    }
    return WithBindings(report, std::move(bindings));
}

std::string FormatSelfTest(std::span<const std::string_view> keys, const SelfTestResult& result)
{
    std::string line = "Layout self-test ";
    switch (result.outcome)
    {
        case SelfTestOutcome::Passed:
            line += "passed: ";
            break;
        case SelfTestOutcome::Failed:
            line += "failed: ";
            break;
        case SelfTestOutcome::NotRun:
            line += "not run: ";
            break;
    }
    for (std::size_t i = 0; i < keys.size(); ++i)
        line += (i == 0 ? "" : ", ") + std::string(keys[i]);
    if (!result.detail.empty()) line += " (" + result.detail + ")";
    if (result.outcome == SelfTestOutcome::Failed) line += ": Engine Features that need it are disabled";
    return line;
}

SelfTestResult RunIsolated(const std::function<SelfTestResult()>& check, std::chrono::milliseconds timeout)
{
#ifdef _WIN32
    (void)check;
    (void)timeout;
    return NotRun("not checked on Windows");
#else
    // Close-on-exec: a process another thread forks and execs meanwhile must not hold the write end, or EOF never comes.
    int pipeFds[2];
    if (pipe2(pipeFds, O_CLOEXEC) != 0) return NotRun("no pipe for the isolated check");
    const pid_t child = fork();
    if (child < 0)
    {
        close(pipeFds[0]);
        close(pipeFds[1]);
        return NotRun("could not fork the isolated check");
    }
    if (child == 0)
    {
        // A crash must end only this child: no crash handler of the server, no core dump of its memory.
        for (const int sig : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT })
            signal(sig, SIG_DFL);
        const rlimit noCore{ 0, 0 };
        setrlimit(RLIMIT_CORE, &noCore);
        close(pipeFds[0]);
        SelfTestResult result;
        try
        {
            result = check();
        }
        catch (const std::exception& exception)
        {
            result = Failed(std::string("threw ") + exception.what());
        }
        char message[256];
        message[0] = static_cast<char>(result.outcome);
        const auto length = std::min(result.detail.size(), sizeof(message) - 1);
        std::memcpy(message + 1, result.detail.data(), length);
        [[maybe_unused]] const auto written = write(pipeFds[1], message, length + 1);
        _exit(0);
    }

    close(pipeFds[1]);
    std::string message;
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    bool timedOut = false;
    while (true)
    {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        pollfd readable{ pipeFds[0], POLLIN, 0 };
        const int ready = left.count() <= 0 ? 0 : poll(&readable, 1, static_cast<int>(left.count()));
        if (ready < 0 && errno == EINTR) continue;
        if (ready == 0)
        {
            timedOut = true;
            break;
        }
        char buffer[256];
        const auto count = ready < 0 ? -1 : read(pipeFds[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break; // EOF: the child exited or crashed
        message.append(buffer, static_cast<std::size_t>(count));
    }
    close(pipeFds[0]);
    if (timedOut) kill(child, SIGKILL);
    int status = 0;
    pid_t waited = 0;
    do
        waited = waitpid(child, &status, 0);
    while (waited < 0 && errno == EINTR);
    const bool reaped = waited == child;

    if (timedOut) return NotRun("timed out after " + std::to_string(timeout.count()) + " ms");
    if (reaped && WIFSIGNALED(status)) return Failed("crashed with signal " + std::to_string(WTERMSIG(status)));
    if (message.empty() || static_cast<std::uint8_t>(message[0]) > static_cast<std::uint8_t>(SelfTestOutcome::NotRun))
        return reaped ? Failed("exited without a result") : NotRun("lost the isolated check");
    return { static_cast<SelfTestOutcome>(message[0]), message.substr(1) };
#endif
}

SelfTestResult CheckSchemaSystem(const SchemaClassFinder& findClass,
                                 const std::function<std::optional<std::int64_t>(std::string_view, std::string_view)>& findField)
{
    std::size_t fieldCount = 0;
    for (const auto className : kSchemaClasses)
    {
        const std::string name(className);
        const auto schemaClass = findClass(className);
        if (!schemaClass) return Failed(name + " not found");
        if (schemaClass->name != className) return Failed(name + " found as \"" + schemaClass->name + "\"");
        if (schemaClass->size <= 0 || schemaClass->size > kMaxClassSize)
            return Failed(name + " has implausible size " + std::to_string(schemaClass->size));
        if (schemaClass->fields.empty()) return Failed(name + " has no fields");
        for (const auto& field : schemaClass->fields)
        {
            if (!IsIdentifier(field.name)) return Failed(name + " has a field named \"" + field.name + "\"");
            const auto where = name + "::" + field.name;
            if (field.offset < 0 || field.offset >= schemaClass->size || field.size < 0 || field.offset + field.size > schemaClass->size)
                return Failed(where + " at " + std::to_string(field.offset) + " size " + std::to_string(field.size) + " does not fit in " +
                              std::to_string(schemaClass->size));
            const auto found = findField(className, field.name);
            if (found != field.offset)
                return Failed(where + " is at " + std::to_string(field.offset) + " but our lookup finds " +
                              (found ? std::to_string(*found) : "nothing"));
            ++fieldCount;
        }
    }
    return Passed(std::to_string(std::size(kSchemaClasses)) + " classes, " + std::to_string(fieldCount) + " fields");
}

SelfTestResult CheckEntityIdentity(const void* instance, const void* const* identityChunks, const EntityLayout& layout)
{
    const auto* identity = Read<const std::byte*>(instance, layout.instanceIdentity);
    if (identity == nullptr) return Failed("entity " + Hex(instance) + " has no identity");
    if (Read<const void*>(identity, 0) != instance) return Failed("identity " + Hex(identity) + " does not point back at its entity");
    const auto index = static_cast<std::int64_t>(Read<std::uint32_t>(identity, layout.handleOffset)) & kEntityHandleIndexMask;
    const auto* chunk = static_cast<const std::byte*>(identityChunks[index / kIdentitiesPerChunk]);
    const auto* expected = chunk == nullptr ? nullptr : chunk + index % kIdentitiesPerChunk * layout.identitySize;
    if (expected != identity)
        return Failed("handle index " + std::to_string(index) + " puts the identity at " + Hex(expected) + ", it is at " + Hex(identity));
    return Passed("entity " + std::to_string(index) + " found at its handle's index");
}

SelfTestResult CheckPawnComponent(const void* pawn, std::span<const std::int64_t> serviceFields, std::int64_t pawnOffset)
{
    std::size_t checked = 0;
    for (const auto field : serviceFields)
    {
        const auto* service = Read<const void*>(pawn, field);
        if (service == nullptr) continue;
        const auto* back = Read<const void*>(service, pawnOffset);
        if (back != pawn)
            return Failed("the service at pawn+" + std::to_string(field) + " points at " + Hex(back) + ", not its pawn " + Hex(pawn));
        ++checked;
    }
    if (checked == 0) return NotRun("the pawn has no services");
    return Passed(std::to_string(checked) + " services point back at their pawn");
}

SelfTestResult CheckSubclassVData(const void* entity, std::int64_t subclassField, std::int64_t vdataOffset)
{
    const auto* vdata = Read<const void*>(entity, subclassField + vdataOffset);
    if (vdata == nullptr) return NotRun("the entity has no VData");
    // Itanium C++ ABI: the vtable's slot -1 is the type_info, whose second word is the mangled class name.
    const auto* const* vtable = Read<const void* const*>(vdata, 0);
    const auto* typeInfo = vtable[-1];
    const std::string_view name = Read<const char*>(typeInfo, sizeof(void*));
    constexpr std::string_view suffix = "VData";
    if (name.size() < suffix.size() || name.substr(name.size() - suffix.size()) != suffix)
        return Failed("the object at the VData pointer is a " + std::string(name.substr(0, 64)) + ", not a VData class");
    return Passed("VData is a " + std::string(name));
}

SelfTestResult CheckGlobalVars(const GlobalVarsSample& first, const GlobalVarsSample& later)
{
    constexpr int kMaxTicks = kTicksPerSecond * 3600;
    if (later.tickCount <= first.tickCount || later.tickCount - first.tickCount > kMaxTicks)
        return Failed("tick count " + std::to_string(first.tickCount) + " -> " + std::to_string(later.tickCount) + " does not advance");
    if (later.curTime < first.curTime)
        return Failed("curtime " + std::to_string(first.curTime) + " -> " + std::to_string(later.curTime) + " runs backwards");
    for (const auto* sample : { &first, &later })
    {
        // The current time lags the tick count by at most a frame of ticks.
        const float tickTime = static_cast<float>(sample->tickCount) / kTicksPerSecond;
        if (!std::isfinite(sample->curTime) || std::fabs(sample->curTime - tickTime) > 1.0f)
            return Failed("curtime " + std::to_string(sample->curTime) + " is not tick " + std::to_string(sample->tickCount) + " / " +
                          std::to_string(kTicksPerSecond));
    }
    if (later.maxClients < 1 || later.maxClients > 128) return Failed("max clients " + std::to_string(later.maxClients));
    if (later.mapName == nullptr) return Failed("no map name");
    const std::string_view map(later.mapName, strnlen(later.mapName, 128));
    if (map.empty() || map.size() >= 128 || !std::all_of(map.begin(), map.end(), [](char c) {
        return std::isgraph(static_cast<unsigned char>(c));
    }))
        return Failed("map name is not a short printable name");
    return Passed("ticks " + std::to_string(first.tickCount) + " -> " + std::to_string(later.tickCount) + ", curtime " +
                  std::to_string(later.curTime) + ", " + std::to_string(later.maxClients) + " max clients, map " + std::string(map));
}

std::span<const KnownConVar> KnownConVars()
{
    // EConVarType: 0 bool, 7 float32.
    // shortcut: two cvars whose type and default never changed; a Valve change to either fails the self-test
    // falsely, update them then.
    static constexpr KnownConVar known[]{
        { "sv_cheats", 0, 0, 1 }, { "host_timescale", 7, 0x3F800000, 4 }, // 1.0f
    };
    return known;
}

SelfTestResult CheckConVarData(std::span<const ConVarSample> samples, std::size_t headerSize)
{
    const auto known = KnownConVars();
    std::string checked;
    for (const auto& sample : samples)
    {
        if (!sample.found) continue;
        const auto expected = std::find_if(known.begin(), known.end(), [&](const KnownConVar& cvar) {
            return cvar.name == sample.name;
        });
        if (expected == known.end()) continue;
        const std::string name(sample.name);
        if (sample.readName == nullptr || std::string_view(sample.readName) != sample.name)
            return Failed(name + " reads back its name as \"" + (sample.readName ? std::string(sample.readName).substr(0, 64) : "") + "\"");
        if (sample.type != expected->type)
            return Failed(name + " reads back type " + std::to_string(sample.type) + ", not " + std::to_string(expected->type));
        const auto mask = expected->valueSize >= 8 ? ~0ull : (1ull << (expected->valueSize * 8)) - 1;
        if ((sample.defaultBits & mask) != expected->defaultBits)
            return Failed(name + " reads back a default value of " + std::to_string(sample.defaultBits & mask));
        if (sample.allocatedSize != 0 && sample.allocatedSize < headerSize + expected->valueSize)
            return Failed(name + "'s ConVarData is allocated with " + std::to_string(sample.allocatedSize) + " bytes, ours needs " +
                          std::to_string(headerSize + expected->valueSize));
        checked += (checked.empty() ? "" : ", ") + name;
        if (sample.allocatedSize != 0) checked += " (" + std::to_string(sample.allocatedSize) + " bytes allocated)";
    }
    if (checked.empty()) return NotRun("none of the known cvars was found");
    return Passed(checked);
}

SelfTestResult CheckKeyValues3(const KeyValues3Sample& sample)
{
    if (!sample.entryPoints) return NotRun("the engine's SaveKV3AsJSON or LoadKV3FromJSON was not found");
    if (!sample.saved) return Failed("the engine could not save our KeyValues3");
    if (sample.json.find(std::to_string(kKeyValues3Int)) == std::string::npos || sample.json.find(kKeyValues3String) == std::string::npos)
        return Failed("the engine saved our KeyValues3 as " + sample.json.substr(0, 96));
    if (!sample.loaded) return Failed("the engine could not load its own json back");
    if (sample.readInt != kKeyValues3Int || sample.readString != kKeyValues3String)
        return Failed("loaded back " + std::to_string(sample.readInt) + " and \"" + sample.readString.substr(0, 32) + "\"");
    return Passed("saved and loaded back an int and a string");
}

} // namespace counterstrikesharp::bindings
