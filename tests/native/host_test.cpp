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
