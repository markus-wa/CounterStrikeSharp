#pragma once

namespace KHook {
class IKHook;
}

namespace counterstrikesharp {

// What the core runs on (Host in GLOSSARY.md): every service it needs from whatever loaded it. The core reaches Metamod
// only through this; the Metamod host (mm_plugin.cpp) implements it in Plugin Mode. The host drives the core's
// lifecycle (start, level start/end, all-plugins-loaded) through Core (core/core.h).
class IHost
{
  public:
    enum class Factory
    {
        Engine,
        Server
    };

    // The named interface (e.g. "Source2Server001") from the engine or server factory: that version or a newer one, or
    // with anyVersion any version. Null when there is none.
    virtual void* FindInterface(Factory factory, const char* name, bool anyVersion) = 0;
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

} // namespace counterstrikesharp
