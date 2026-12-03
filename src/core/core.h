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
class Core
{
  public:
    // False, with the reason in error, when CounterStrikeSharp cannot run; the host then gives up loading it.
    bool Start(IHost& host, char* error, size_t maxlen);
    void Stop();

    void OnLevelStart(const char* mapName);
    void OnLevelEnd();
    void OnAllPluginsLoaded();

  private:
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
};

} // namespace counterstrikesharp
