#include <doctest.h>

#include <utility>
#include <string>
#include <vector>

#include "core/host.h"

using counterstrikesharp::FindInterface;

namespace {
// A factory that exposes the names in `exposed` and records every name asked for.
std::vector<std::string> exposed;
std::vector<std::string> asked;
int marker;

void* FakeFactory(const char* name, int*)
{
    asked.emplace_back(name);
    for (const auto& e : exposed)
        if (e == name) return &marker;
    return nullptr;
}

void Expose(std::vector<std::string> names)
{
    exposed = std::move(names);
    asked.clear();
}
} // namespace

TEST_CASE("FindInterface finds the exact version first")
{
    Expose({ "Source2Server001", "Source2Server002" });
    CHECK(FindInterface(FakeFactory, "Source2Server001", false) == &marker);
    CHECK(asked == std::vector<std::string>{ "Source2Server001" });
}

TEST_CASE("FindInterface falls back to a newer version, never an older one")
{
    Expose({ "VEngineCvar005", "VEngineCvar009" });
    CHECK(FindInterface(FakeFactory, "VEngineCvar007", false) == &marker);
    CHECK(asked.back() == "VEngineCvar009");
    CHECK(asked.front() == "VEngineCvar007");

    Expose({ "VEngineCvar005" });
    CHECK(FindInterface(FakeFactory, "VEngineCvar007", false) == nullptr);
    CHECK(asked.back() == "VEngineCvar999");
}

TEST_CASE("FindInterface with anyVersion searches from 001 up")
{
    Expose({ "NetworkServerService_003" });
    CHECK(FindInterface(FakeFactory, "NetworkServerService_007", true) == &marker);
    CHECK(asked == std::vector<std::string>{ "NetworkServerService_001", "NetworkServerService_002", "NetworkServerService_003" });
}

TEST_CASE("FindInterface tries a name without a 3-digit version only as is")
{
    for (const char* name : { "Foo", "Foo1", "Foo0001", "001" })
    {
        Expose({});
        CHECK(FindInterface(FakeFactory, name, false) == nullptr);
        CHECK(asked == std::vector<std::string>{ name });
    }
}

namespace {
using counterstrikesharp::ICore;
using counterstrikesharp::kCoreAbiVersion;

struct FakeCore final : ICore
{
    bool Start(counterstrikesharp::IHost&, char*, size_t) override { return true; }
    bool StartOnOwnHost(const counterstrikesharp::ProxyServices&, char*, size_t) override { return true; }
    void Stop() override {}
    void OnLevelStart(const char*) override {}
    void OnLevelEnd() override {}
    void OnAllPluginsLoaded() override {}
} fakeCore;

int coreVersion;
int hostVersionSeen;

// A core of version coreVersion, with the entry's contract (core/core.cpp CounterStrikeSharpCore).
ICore* CoreEntry(int hostAbiVersion, int* coreAbiVersion)
{
    hostVersionSeen = hostAbiVersion;
    *coreAbiVersion = coreVersion;
    return hostAbiVersion == coreVersion ? &fakeCore : nullptr;
}

// A core from before the version check: ignores the arguments, writes no version.
ICore* UncheckedEntry(int, int*) { return &fakeCore; }

// A core that accepts any host (a later, laxer entry): the host still refuses it.
ICore* LaxEntry(int, int* coreAbiVersion)
{
    *coreAbiVersion = coreVersion;
    return &fakeCore;
}
} // namespace

TEST_CASE("GetCore takes a core of this ABI version")
{
    char error[256] = "";
    coreVersion = kCoreAbiVersion;
    CHECK(counterstrikesharp::GetCore(CoreEntry, error, sizeof(error)) == &fakeCore);
    CHECK(hostVersionSeen == kCoreAbiVersion);
    CHECK(std::string(error).empty());
}

TEST_CASE("GetCore refuses a core of another ABI version, naming both")
{
    char error[256] = "";
    coreVersion = kCoreAbiVersion + 1;
    CHECK(counterstrikesharp::GetCore(CoreEntry, error, sizeof(error)) == nullptr);
    const std::string expected =
        "ABI version " + std::to_string(kCoreAbiVersion + 1) + ", this binary needs " + std::to_string(kCoreAbiVersion);
    CHECK(std::string(error).find(expected) != std::string::npos);

    CHECK(counterstrikesharp::GetCore(LaxEntry, error, sizeof(error)) == nullptr);
}

TEST_CASE("GetCore refuses a core that reports no ABI version")
{
    char error[256] = "";
    CHECK(counterstrikesharp::GetCore(UncheckedEntry, error, sizeof(error)) == nullptr);
    CHECK(std::string(error).find("ABI version 0") != std::string::npos);
}
