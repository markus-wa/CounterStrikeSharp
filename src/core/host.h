#pragma once

#include <cstddef>

namespace KHook {
class IKHook;
}

// The SDK's interface factory type (tier0/platform_compile_base.h), repeated so that this header needs no SDK.
typedef void* (*CreateInterfaceFn)(const char* pName, int* pReturnCode);

namespace counterstrikesharp {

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
    // reachable.
    virtual void* MetaFactory(const char* name) = 0;

  protected:
    ~IHost() = default;
};

// The named interface (e.g. "Source2Server001") from factory: that version or a newer one, or with anyVersion any
// version from 001 up. Null when there is none. Same search as Metamod's VInterfaceMatch, so that every Host finds the
// same interfaces, except that a name without a 3-digit version is tried only as is (Metamod's search never ends there).
void* FindInterface(CreateInterfaceFn factory, const char* name, bool anyVersion);

// The core library (counterstrikesharp_core.so/.dll) as its Host drives it.
class ICore
{
  public:
    // False, with the reason in error, when CounterStrikeSharp cannot run; the host then gives up loading it.
    virtual bool Start(IHost& host, char* error, size_t maxlen) = 0;
    virtual void Stop() = 0;

    virtual void OnLevelStart(const char* mapName) = 0;
    virtual void OnLevelEnd() = 0;
    virtual void OnAllPluginsLoaded() = 0;

  protected:
    ~ICore() = default;
};

// The core library's entry, its export CounterStrikeSharpCore (core/core.cpp), which a Host looks up after loading the
// library. (Its other export, InvokeNative, is the managed API's.)
using CoreEntryFn = ICore* (*)();

} // namespace counterstrikesharp
