#include "core/own_host.h"

#include <dlfcn.h>
#include <cstdio>
#include <cstring>
#include <string>

#include <engine2/iengineservicemgr.h>

#include "core/globals.h"
#include "core/log.h"
#include "core/own_khook.h"
#include "core/slot_binding_keys.h"
#include "core/slot_hooks.h"

namespace counterstrikesharp {
namespace {

IHost* g_metamodHost;

class OwnHostImpl final : public IHost
{
  public:
    explicit OwnHostImpl(const ProxyServices& services)
        : m_engineFactory(services.engineFactory), m_serverFactory(services.serverFactory), m_gameDirectory(services.gameDirectory)
    {
    }

    CreateInterfaceFn EngineFactory() override { return m_engineFactory; }
    CreateInterfaceFn ServerFactory() override { return m_serverFactory; }
    KHook::IKHook* KHookInstance() override { return static_cast<KHook::IKHook*>(OwnKHookInstance()); }

    void ConsolePrint(const char* message) override
    {
        using MsgFn = void (*)(const char* format, ...);
        static const auto msg = [] {
            void* tier0 = dlopen("libtier0.so", RTLD_NOW | RTLD_NOLOAD);
            return tier0 ? reinterpret_cast<MsgFn>(dlsym(tier0, "Msg")) : nullptr;
        }();
        if (msg) msg("%s", message);
        else
            fputs(message, stdout);
    }

    const char* GameDirectory() override { return m_gameDirectory.c_str(); }

    void* MetaFactory(const char* name) override { return g_metamodHost ? g_metamodHost->MetaFactory(name) : nullptr; }
    HostMode Mode() override { return HostMode::Proxy; }
    bool IsMetamodLoaded() override { return g_metamodHost != nullptr; }

  private:
    CreateInterfaceFn m_engineFactory;
    CreateInterfaceFn m_serverFactory;
    std::string m_gameDirectory;
};

// Hooks registered from the engine's calls into ours: a failure is logged, never thrown into the engine.
template <class F> void HookLevelEvents(F hook)
{
    try
    {
        hook();
    }
    catch (const std::exception& exception)
    {
        CSSHARP_CORE_ERROR("Could not hook level start/end, OnMapEnd will not fire: {}", exception.what());
    }
}

// Level start/end where Metamod's provider takes them (core/provider/source2/provider_source2.cpp, Hook_LoopInitPost and
// Hook_LoopShutdownPost): after the "game" loop mode's LoopInit a level started, after its LoopShutdown it ended. Like
// Metamod it passes on every one; the core fires OnMapEnd only after a level start. Metamod hooks the loop mode and its
// factory per instance and drops them on DestroyLoopMode/UnregisterLoopMode; this hooks their vtables at the first
// instance and filters on the current one, which needs no teardown while the core runs.
class LevelEvents
{
  public:
    explicit LevelEvents(ICore& core) : m_core(core) {}

    void Hook()
    {
        // Without the loop-mode Engine Feature (logged with the other Engine Features) there is no level end in Proxy
        // Mode: OnMapEnd never fires. OnMapStart does not depend on it (core's StartupServer hook).
        if (bindings::ShouldRegisterHooks(bindings::features::LoopMode, "level start/end (OnMapEnd) hooks"))
            HookSlot(m_hooks, SlotMethod{ bindings::slots::IEngineServiceMgr_RegisterLoopMode, &IEngineServiceMgr::RegisterLoopMode },
                     globals::engineServiceManager, this, &LevelEvents::RegisterLoopMode, nullptr);
    }

  private:
    // shortcut: ILoopModeFactory and ILoopMode are hooked at their compiled slots (like Metamod, and like the Proxy's
    // IAppSystem slots), not through Slot Bindings: these are the first slots of interfaces without a base class, which
    // never moved; add Slot Bindings when one does.
    static constexpr int kCreateLoopModeSlot = 2; // ILoopModeFactory::CreateLoopMode
    static constexpr int kLoopInitSlot = 0; // ILoopMode::LoopInit
    static constexpr int kLoopShutdownSlot = 1; // ILoopMode::LoopShutdown

    KHook::Return<void> RegisterLoopMode(IEngineServiceMgr*, const char* name, ILoopModeFactory* factory, void**)
    {
        if (strcmp(name, "game") != 0) return { KHook::Action::Ignore };
        if (!m_factory)
            HookLevelEvents([&] {
                m_hooks.AddGlobalIndex<ILoopModeFactory, ILoopMode*>(kCreateLoopModeSlot, *reinterpret_cast<void***>(factory), this,
                                                                     nullptr, &LevelEvents::CreateLoopModePost);
            });
        m_factory = factory;
        return { KHook::Action::Ignore };
    }

    KHook::Return<ILoopMode*> CreateLoopModePost(ILoopModeFactory* factory)
    {
        ILoopMode* loopMode = *static_cast<ILoopMode**>(KHook::GetOriginalValuePtr());
        if (factory != m_factory || !loopMode) return { KHook::Action::Ignore, nullptr };
        if (!m_loopMode)
            HookLevelEvents([&] {
                void** vtable = *reinterpret_cast<void***>(loopMode);
                m_hooks.AddGlobalIndex<ILoopMode, bool, KeyValues*, ILoopModePrerequisiteRegistry*>(kLoopInitSlot, vtable, this, nullptr,
                                                                                                    &LevelEvents::LoopInitPost);
                m_hooks.AddGlobalIndex<ILoopMode, void>(kLoopShutdownSlot, vtable, this, nullptr, &LevelEvents::LoopShutdownPost);
            });
        m_loopMode = loopMode;
        return { KHook::Action::Ignore, nullptr };
    }

    KHook::Return<bool> LoopInitPost(ILoopMode* loopMode, KeyValues*, ILoopModePrerequisiteRegistry*)
    {
        // shortcut: no map name (the core only traces it; OnMapStart takes it from the global vars in both modes);
        // reading it from the KeyValues ("levelname") would add a tier0 import. Pass it when the core needs it.
        if (loopMode == m_loopMode) m_core.OnLevelStart("");
        return { KHook::Action::Ignore, false };
    }

    KHook::Return<void> LoopShutdownPost(ILoopMode* loopMode)
    {
        if (loopMode == m_loopMode) m_core.OnLevelEnd();
        return { KHook::Action::Ignore };
    }

    ICore& m_core;
    HookSet m_hooks;
    ILoopModeFactory* m_factory = nullptr;
    ILoopMode* m_loopMode = nullptr;
};

} // namespace

void SetOwnHostMetamod(IHost* metamodHost) { g_metamodHost = metamodHost; }

IHost& OwnHost(const ProxyServices& services)
{
    static auto* host = new OwnHostImpl(services); // leaked: see the header
    return *host;
}

void HookOwnLevelEvents(ICore& core)
{
    static auto* events = new LevelEvents(core); // leaked like the host: the core keeps no reference to it
    HookLevelEvents([] {
        events->Hook();
    });
}

} // namespace counterstrikesharp
