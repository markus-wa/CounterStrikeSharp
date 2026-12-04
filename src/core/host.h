#pragma once

#include <cstddef>
#include <cstdio>

namespace KHook {
class IKHook;
}

// The SDK's interface factory type (tier0/platform_compile_base.h), repeated so that this header needs no SDK.
typedef void* (*CreateInterfaceFn)(const char* pName, int* pReturnCode);

namespace counterstrikesharp {

// How CounterStrikeSharp was loaded (GLOSSARY.md: Plugin Mode, Proxy Mode). The managed API's Server.HostMode has the
// same values.
enum class HostMode : int
{
    Plugin = 0,
    Proxy = 1,
};

// What the core runs on (Host in GLOSSARY.md): every service it needs from whatever loaded it. The core reaches Metamod
// only through this; the Metamod host in the Bootstrap (mm_plugin.cpp) implements it in Plugin Mode. The host drives the
// core's lifecycle (start, level start/end, all-plugins-loaded) through ICore.
class IHost
{
  public:
    virtual CreateInterfaceFn EngineFactory() = 0;
    virtual CreateInterfaceFn ServerFactory() = 0;
    // The KHook instance every hook of the core goes through.
    virtual KHook::IKHook* KHookInstance() = 0;
    virtual void ConsolePrint(const char* message) = 0;
    // The mod directory (game/csgo).
    virtual const char* GameDirectory() = 0;
    // An interface exposed through Metamod (by Metamod or one of its plugins). Null when there is none or Metamod is not
    // reachable (in Proxy Mode: while the Bootstrap has not handed Metamod's API over, ICore::AttachMetamod).
    virtual void* MetaFactory(const char* name) = 0;
    virtual HostMode Mode() = 0;
    // Whether Metamod's API is reachable, so that MetaFactory can find something.
    virtual bool IsMetamodLoaded() = 0;

  protected:
    ~IHost() = default;
};

// The named interface (e.g. "Source2Server001") from factory: that version or a newer one, or with anyVersion any
// version from 001 up. Null when there is none. Same search as Metamod's VInterfaceMatch, so that every Host finds the
// same interfaces, except that a name without a 3-digit version is tried only as is (Metamod's search never ends there).
void* FindInterface(CreateInterfaceFn factory, const char* name, bool anyVersion);

// The version of the contract in this header (IHost, ICore, ProxyServices, the core's entry): the Bootstrap, the Proxy and
// the core each build it in, and a host only drives a core of its own version, so that a mixed install fails with a clear
// reason instead of crashing. Bump it on any change to these types.
constexpr int kCoreAbiVersion = 4;

// What the Proxy hands the core in Proxy Mode, from which the core builds the own host (core/own_host.cpp).
struct ProxyServices
{
    CreateInterfaceFn engineFactory; // the factory the engine passed to ISource2ServerConfig::Connect
    CreateInterfaceFn serverFactory; // the real server's CreateInterface
    const char* gameDirectory; // the mod directory (game/csgo), absolute
};

// The core library (counterstrikesharp_core.so/.dll) as its Host drives it.
class ICore
{
  public:
    // False, with the reason in error, when CounterStrikeSharp cannot run (also while it already runs, one core per
    // process, and after Stop, as .NET cannot start again); the host then gives up loading it.
    virtual bool Start(IHost& host, char* error, size_t maxlen) = 0;
    // Start, on the own host built from the Proxy's services (Proxy Mode).
    virtual bool StartOnOwnHost(const ProxyServices& services, char* error, size_t maxlen) = 0;
    // Whether Stop is safe now: false, with the reason in error, while the server runs. The engine keeps calling the
    // core's game system, which cannot be removed, `meta unload` runs inside the core's own console command hook, and
    // .NET cannot start again in the same process. Metamod unloads its plugins after the server's Shutdown, outside any
    // console command, and by then the engine has shut the game system down.
    virtual bool CanStop(char* error, size_t maxlen) = 0;
    virtual void Stop() = 0;

    // Proxy Mode under Metamod: the Bootstrap hands over Metamod's API as its Metamod host, whose MetaFactory the own
    // host answers with; null withdraws it (`meta unload` of the Bootstrap). Also before Start: Metamod loads its plugins
    // before the Proxy starts the core. The Bootstrap then also forwards Metamod's all-plugins-loaded.
    virtual void AttachMetamod(IHost* metamodHost) = 0;

    virtual void OnLevelStart(const char* mapName) = 0;
    virtual void OnLevelEnd() = 0;
    // Fires the core's all-plugins-loaded once: see AllPluginsLoadedGate.
    virtual void OnAllPluginsLoaded() = 0;

  protected:
    ~ICore() = default;
};

// The core library's entry, its export CounterStrikeSharpCore (core/core.cpp), which a Host looks up after loading the
// library. (Its other export, InvokeNative, is the managed API's.) It writes the core's kCoreAbiVersion to coreAbiVersion
// and returns null when hostAbiVersion is another. This signature never changes, so that any host can tell any core's
// version.
using CoreEntryFn = ICore* (*)(int hostAbiVersion, int* coreAbiVersion);

// The core from its entry, or null with the reason in error when the core's ABI version is not this binary's. Checked on
// both sides: the entry refuses a host of another version, and this refuses a core of another one (also one older than
// this check, which writes no version). The core's version goes to coreAbiVersionOut too, when given.
inline ICore* GetCore(CoreEntryFn entry, char* error, size_t maxlen, int* coreAbiVersionOut = nullptr)
{
    int coreAbiVersion = 0;
    ICore* core = entry(kCoreAbiVersion, &coreAbiVersion);
    if (coreAbiVersionOut) *coreAbiVersionOut = coreAbiVersion;
    if (core && coreAbiVersion == kCoreAbiVersion) return core;
    snprintf(error, maxlen, "the CounterStrikeSharp core has ABI version %d, this binary needs %d (mixed install?)", coreAbiVersion,
             kCoreAbiVersion);
    return nullptr;
}

// When the core fires all-plugins-loaded: once (the core starts once per process; it counts only calls while it runs),
// at the later of its host's call and, while Metamod's API is attached (Proxy Mode under Metamod), the Bootstrap's. The
// Proxy calls after the server's Init; Metamod's loader runs that Init from its own Init thunk, then tells its plugins
// (the Bootstrap among them), so the Bootstrap's call comes last and Metamod plugins have seen their all-plugins-loaded
// too.
class AllPluginsLoadedGate
{
  public:
    void SetMetamodAttached(bool attached) { m_metamodAttached = attached; }

    // Whether this call is the one that fires.
    bool Call()
    {
        if (m_fired || ++m_calls < (m_metamodAttached ? 2 : 1)) return false;
        m_fired = true;
        return true;
    }

  private:
    int m_calls = 0;
    bool m_fired = false;
    bool m_metamodAttached = false;
};

} // namespace counterstrikesharp
