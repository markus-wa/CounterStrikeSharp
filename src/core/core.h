#pragma once

#include <cstddef>

#include <engine2/iengineservicemgr.h>
#include <engine2/inetworkserverservice.h>
#include <engine2/isource2server.h>
#include <igameevents.h>

#include "core/hooks.h"
#include "core/host.h"

namespace counterstrikesharp {

// CounterStrikeSharp's core, run by a Host: the host starts and stops it and forwards its level and all-plugins-loaded
// events; everything the core needs from the host goes through IHost.
class Core final : public ICore
{
  public:
    bool Start(IHost& host, char* error, size_t maxlen) override;
    bool StartOnOwnHost(const ProxyServices& services, char* error, size_t maxlen) override;
    void Stop() override;
    void AttachMetamod(IHost* metamodHost) override;

    void OnLevelStart(const char* mapName) override;
    void OnLevelEnd() override;
    void OnAllPluginsLoaded() override;

  private:
    // Start, on the Bootstrap's Metamod host (Plugin Mode) or the own host (Proxy Mode).
    bool StartOn(IHost& host, bool proxyMode, char* error, size_t maxlen);

    KHook::Return<void> Hook_GameFrame(IServerGameDLL* hookThis, bool simulating, bool bFirstTick, bool bLastTick);
    KHook::Return<void>
    Hook_StartupServer(INetworkServerService* hookThis, const GameSessionConfiguration_t& config, ISource2WorldSession*, const char*);
    KHook::Return<void> Hook_RegisterLoopMode(IEngineServiceMgr* hookThis,
                                              const char* pszLoopModeName,
                                              ILoopModeFactory* pLoopModeFactory,
                                              void** ppGlobalPointer);
    KHook::Return<int> Hook_LoadEventsFromFile(IGameEventManager2* hookThis, const char* filename, bool bSearchAll);
    KHook::Return<IEngineService*> Hook_FindService(IEngineServiceMgr* hookThis, const char* serviceName);

    HookSet m_hooks;
    bool m_has_level_initialized = false;
    // Between a successful Start and Stop. A second Start meanwhile (Plugin Mode's Bootstrap next to a core the Proxy
    // runs) is refused: it would switch the KHook instance under live hooks.
    bool m_running = false;
    AllPluginsLoadedGate m_allPluginsLoaded;
    bool m_metamodAttached = false; // ICore::AttachMetamod
};

} // namespace counterstrikesharp
