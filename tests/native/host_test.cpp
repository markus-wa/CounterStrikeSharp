#include <doctest.h>

#include <utility>
#include <string>
#include <vector>

#include "core/host.h"
#include "core/own_host.h"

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
    bool CanStop(char*, size_t) override { return true; }
    void Stop() override {}
    void AttachMetamod(counterstrikesharp::IHost*) override {}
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

using counterstrikesharp::AllPluginsLoadedGate;

TEST_CASE("All-plugins-loaded fires at the host's call without Metamod's API (Plugin Mode, Proxy Mode alone)")
{
    AllPluginsLoadedGate gate;
    gate.Start();
    CHECK(gate.Call());
    CHECK_FALSE(gate.Call()); // once per start
}

TEST_CASE("All-plugins-loaded under Metamod in Proxy Mode fires at the later of the Proxy's and the Bootstrap's call")
{
    AllPluginsLoadedGate gate;
    gate.SetMetamodAttached(true); // the Bootstrap's Load, before the Proxy starts the core
    gate.Start();
    CHECK_FALSE(gate.Call()); // the Proxy, after the server's Init
    CHECK(gate.Call()); // the Bootstrap, from Metamod's DLLInit_Post
    CHECK_FALSE(gate.Call());
}

TEST_CASE("All-plugins-loaded does not fire again when a Bootstrap attaches or detaches after it fired")
{
    AllPluginsLoadedGate gate;
    gate.Start();
    CHECK(gate.Call()); // Metamod core missing: no Bootstrap, the Proxy's call fires
    gate.SetMetamodAttached(true); // `meta load` of the Bootstrap later
    CHECK_FALSE(gate.Call());
    gate.SetMetamodAttached(false); // `meta unload`
    CHECK_FALSE(gate.Call());
}

TEST_CASE("All-plugins-loaded fires again after a new start (Plugin Mode reload)")
{
    AllPluginsLoadedGate gate;
    gate.Start();
    CHECK(gate.Call());
    gate.Start();
    CHECK(gate.Call());
}

using counterstrikesharp::PlanWritePathReset;
using counterstrikesharp::ProxySearchPathMarker;

TEST_CASE("The Proxy's search path marker comes from the core library's addons directory")
{
    CHECK(ProxySearchPathMarker("/srv/game/csgo/addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp_core.so") ==
          "/addons/counterstrikesharp/proxy/");
    CHECK(ProxySearchPathMarker("/srv/game/csgo/addons/css-test/bin/linuxsteamrt64/counterstrikesharp_core.so") ==
          "/addons/css-test/proxy/");
    CHECK(ProxySearchPathMarker("/srv/counterstrikesharp_core.so").empty());
    CHECK(ProxySearchPathMarker("").empty()); // dladdr failed
}

TEST_CASE("The write path reset takes the Proxy's search paths out and writes to the first GAME path left")
{
    // Proxy Mode without Metamod, as the engine lists it; under Metamod the same after Metamod's own reset.
    const std::string game = "/srv/game/", proxy = "csgo/addons/counterstrikesharp/proxy/";
    const auto reset = PlanWritePathReset({ { "CONTENT", "/srv/content/" + proxy },
                                            { "CONTENT", "/srv/content/csgo/" },
                                            { "GAME", game + proxy },
                                            { "GAME", game + "csgo/" },
                                            { "GAME", game + "core/" },
                                            { "GAMEBIN", game + proxy + "bin/linuxsteamrt64/" },
                                            { "GAMEBIN", game + proxy + "bin" },
                                            { "GAMEBIN", game + "csgo/bin/linuxsteamrt64/" },
                                            { "SHADER_SOURCE_MOD", "/srv/src/shaders/" + proxy } },
                                          "/addons/counterstrikesharp/proxy/");
    CHECK(reset.defaultWritePath == game + "csgo/");
    REQUIRE(reset.remove.size() == 5);
    CHECK(reset.remove[0].pathId == "CONTENT");
    CHECK(reset.remove[1].path == game + proxy);
    CHECK(reset.remove[3].path == game + proxy + "bin"); // without the trailing slash too
    CHECK(reset.remove[4].pathId == "SHADER_SOURCE_MOD");
}

TEST_CASE("The write path reset never writes to Metamod's directory, which stays when Metamod's own reset did not run")
{
    // Under Metamod with its core missing, or with the Proxy's line above Metamod's: Metamod's paths are still there.
    const std::string game = "/srv/game/csgo/";
    const auto reset = PlanWritePathReset({ { "GAME", game + "addons/metamod/" },
                                            { "GAME", game + "addons/counterstrikesharp/proxy/" },
                                            { "GAME", game },
                                            { "GAMEBIN", game + "addons/metamod/bin/" } },
                                          "/addons/counterstrikesharp/proxy/");
    CHECK(reset.defaultWritePath == game);
    REQUIRE(reset.remove.size() == 1); // Metamod's paths are Metamod's to remove
    CHECK(reset.remove[0].path == game + "addons/counterstrikesharp/proxy/");
}

TEST_CASE("The write path reset changes nothing without a search path of the Proxy or without a GAME path to write to")
{
    const std::string marker = "/addons/counterstrikesharp/proxy/";
    CHECK(PlanWritePathReset({ { "GAME", "/srv/game/csgo/addons/metamod/" }, { "GAME", "/srv/game/csgo/" } }, marker).remove.empty());
    CHECK(PlanWritePathReset({ { "GAME", "/srv/game/csgo/addons/counterstrikesharp/proxy-old/" }, { "GAME", "/srv/game/csgo/" } }, marker)
              .remove.empty());
    const auto noGame =
        PlanWritePathReset({ { "GAME", "/srv/game/csgo/addons/counterstrikesharp/proxy/" }, { "MOD", "/srv/game/csgo/" } }, marker);
    CHECK(noGame.remove.empty());
    CHECK(noGame.defaultWritePath.empty());
    CHECK(PlanWritePathReset({ { "GAME", "/srv/game/csgo/addons/counterstrikesharp/proxy/" }, { "GAME", "/srv/game/csgo/" } }, "")
              .remove.empty());
}
