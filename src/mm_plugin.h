/**
 * vim: set ts=4 sw=4 tw=99 noet :
 * ======================================================
 * Metamod:Source Sample Plugin
 * Written by AlliedModders LLC.
 * ======================================================
 *
 * This software is provided 'as-is', without any express or implied warranty.
 * In no event will the authors be held liable for any damages arising from
 * the use of this software.
 *
 * This sample plugin is public domain.
 */

#define VPROF_LEVEL 1

#ifndef _INCLUDE_METAMOD_SOURCE_STUB_PLUGIN_H_
#define _INCLUDE_METAMOD_SOURCE_STUB_PLUGIN_H_

#include <ISmmPlugin.h>

#include "core/host.h"

namespace counterstrikesharp {

// The Bootstrap and the Metamod host: Metamod loads this plugin, which loads the core library from its own directory. In
// Plugin Mode it runs the core on Metamod's API and KHook; in Proxy Mode (the Proxy is Metamod's game DLL and runs the
// core) it only hands the core Metamod's API and all-plugins-loaded. The only code that includes Metamod headers.
class CounterStrikeSharpMMPlugin : public ISmmPlugin, public IMetamodListener, public IHost
{
  public:
    bool Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late) override;
    bool Unload(char* error, size_t maxlen) override;
    bool Pause(char* error, size_t maxlen) override;
    bool Unpause(char* error, size_t maxlen) override;
    void AllPluginsLoaded() override;

    void OnLevelInit(char const* pMapName,
                     char const* pMapEntities,
                     char const* pOldLevel,
                     char const* pLandmarkName,
                     bool loadGame,
                     bool background) override;
    void OnLevelShutdown() override;

  public: // IHost
    CreateInterfaceFn EngineFactory() override;
    CreateInterfaceFn ServerFactory() override;
    KHook::IKHook* KHookInstance() override;
    void ConsolePrint(const char* message) override;
    const char* GameDirectory() override;
    void* MetaFactory(const char* name) override;
    HostMode Mode() override;
    bool IsMetamodLoaded() override;

  public:
    const char* GetAuthor() override;
    const char* GetName() override;
    const char* GetDescription() override;
    const char* GetURL() override;
    const char* GetLicense() override;
    const char* GetVersion() override;
    const char* GetDate() override;
    const char* GetLogTag() override;

  private:
    ICore* m_core = nullptr;
    bool m_proxyMode = false;
    PluginId m_startedBy = 0; // the Metamod plugin whose Load started the core (Plugin Mode); 0 below Pl_MinId: none
};

extern CounterStrikeSharpMMPlugin gPlugin;

#endif //_INCLUDE_METAMOD_SOURCE_STUB_PLUGIN_H_
}

PLUGIN_GLOBALVARS();
