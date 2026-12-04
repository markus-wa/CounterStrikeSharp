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

#include "mm_plugin.h"

#include <cstdio>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define VERSION_STRING  "v" SEMVER " @ " GITHUB_SHA
#define BUILD_TIMESTAMP __DATE__ " " __TIME__

PLUGIN_EXPOSE(CounterStrikeSharpMMPlugin, counterstrikesharp::gPlugin);

namespace counterstrikesharp {

CounterStrikeSharpMMPlugin gPlugin;

// The core library in this binary's directory (bin/<platform>/). Never unloaded: it hosts the .NET runtime, which
// cannot be unloaded, so it stays loaded after `meta unload` and a later Load gets the same core back, as the single
// binary before the split did. The Bootstrap pins itself for the same reason: the core keeps pointing at its host
// (globals::host) after Stop, so `meta unload` must not unmap it, which the single binary never was either.
static ICore* LoadCore(char* error, size_t maxlen)
{
    CoreEntryFn entry = nullptr;
#ifdef _WIN32
    HMODULE self = nullptr;
    std::wstring path(32768, L'\0');
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&LoadCore),
                            &self))
    {
        snprintf(error, maxlen, "Could not locate and pin the CounterStrikeSharp Bootstrap: error %lu", GetLastError());
        return nullptr;
    }
    path.resize(GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size())));
    path.erase(path.find_last_of(L"\\/") + 1).append(L"counterstrikesharp_core.dll");
    HMODULE core = LoadLibraryW(path.c_str());
    if (!core)
    {
        snprintf(error, maxlen, "Could not load counterstrikesharp_core.dll next to the Bootstrap: error %lu", GetLastError());
        return nullptr;
    }
    entry = reinterpret_cast<CoreEntryFn>(GetProcAddress(core, "CounterStrikeSharpCore"));
#else
    Dl_info self{};
    if (!dladdr(reinterpret_cast<void*>(&LoadCore), &self) || !self.dli_fname ||
        !dlopen(self.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE))
    {
        snprintf(error, maxlen, "Could not locate and pin the CounterStrikeSharp Bootstrap");
        return nullptr;
    }
    std::string path(self.dli_fname);
    path.erase(path.find_last_of('/') + 1).append("counterstrikesharp_core.so");
    void* core = dlopen(path.c_str(), RTLD_NOW);
    if (!core)
    {
        snprintf(error, maxlen, "Could not load the CounterStrikeSharp core: %s", dlerror());
        return nullptr;
    }
    entry = reinterpret_cast<CoreEntryFn>(dlsym(core, "CounterStrikeSharpCore"));
#endif
    if (!entry)
    {
        snprintf(error, maxlen, "The CounterStrikeSharp core library has no CounterStrikeSharpCore export");
        return nullptr;
    }
    return GetCore(entry, error, maxlen);
}

// Proxy Mode: CounterStrikeSharp's Proxy (proxy/bin/<platform>/libserver.so in this install) is loaded as Metamod's game
// DLL, so it runs the core on its own host. Found by file, not by name: Metamod's loader names it by its `Game` path.
// Tested by the presence of its marker export, not its value: Metamod's loader calls the Proxy's Init (which starts the
// core) only after loading its plugins, so the Proxy runs no core yet during this Load.
static bool ProxyLoaded()
{
#ifdef _WIN32
    return false; // shortcut: no Windows Proxy (proxy/bin/win64/server.dll) yet, until ticket 13
#else
    Dl_info self{};
    if (!dladdr(reinterpret_cast<void*>(&ProxyLoaded), &self) || !self.dli_fname) return false;
    std::string path(self.dli_fname);
    path.erase(path.find_last_of('/') + 1).append("../../proxy/bin/linuxsteamrt64/libserver.so");
    void* proxy = dlopen(path.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (!proxy) return false;
    const bool marked = dlsym(proxy, "CounterStrikeSharpProxyCore") != nullptr;
    dlclose(proxy);
    return marked;
#endif
}

bool CounterStrikeSharpMMPlugin::Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late)
{
    PLUGIN_SAVEVARS();
    m_proxyMode = ProxyLoaded();
    if (m_proxyMode)
    {
        // The same core library the Proxy runs or is about to start (one per process): only Metamod's API and its
        // all-plugins-loaded go to it. Level events are the own host's, so no Metamod listener.
        m_core = LoadCore(error, maxlen);
        if (!m_core) return false;
        m_core->AttachMetamod(this);
        META_CONPRINT("[CounterStrikeSharp] Proxy Mode: the Proxy runs the core, the Bootstrap only hands it Metamod's API\n");
        return true;
    }
    if (!KHook::__exported__khook)
    {
        snprintf(error, maxlen, "CounterStrikeSharp requires Metamod with KHook (plugin API 18)");
        return false;
    }
    m_core = LoadCore(error, maxlen);
    if (!m_core) return false;
    ismm->AddListener(this, this);
    if (!m_core->Start(*this, error, maxlen)) return false;
    m_startedBy = id;
    return true;
}

bool CounterStrikeSharpMMPlugin::Unload(char* error, size_t maxlen)
{
    // In Proxy Mode the core runs on: MetaFactory finds nothing until a Bootstrap hands Metamod's API over again.
    if (m_proxyMode)
    {
        m_core->AttachMetamod(nullptr);
        return true;
    }
    // Only the Metamod plugin that started the core stops it. Metamod also unloads a Load it refused (at the latest at
    // quit), for instance one that found the core already running after `meta force_unload` had dropped the plugin that
    // started it and freed the KHook instance the core's hooks were on.
    auto* plugins = static_cast<SourceMM::ISmmPluginManager*>(g_SMAPI->MetaFactory(MMIFACE_PLMANAGER, nullptr, nullptr));
    if (!plugins->Query(m_startedBy, nullptr, nullptr, nullptr)) return true;
    // Refused while the server runs: `meta unload` keeps CounterStrikeSharp loaded. `meta force_unload` drops it anyway,
    // and Metamod then removes every hook of the core's KHook instance (Metamod's per-plugin one): the core is left
    // without hooks until the server restarts.
    if (!m_core->CanStop(error, maxlen)) return false;
    m_core->Stop();
    return true;
}

void CounterStrikeSharpMMPlugin::AllPluginsLoaded() { m_core->OnAllPluginsLoaded(); }

void CounterStrikeSharpMMPlugin::OnLevelInit(
    char const* pMapName, char const* pMapEntities, char const* pOldLevel, char const* pLandmarkName, bool loadGame, bool background)
{
    m_core->OnLevelStart(pMapName);
}

void CounterStrikeSharpMMPlugin::OnLevelShutdown() { m_core->OnLevelEnd(); }

CreateInterfaceFn CounterStrikeSharpMMPlugin::EngineFactory() { return g_SMAPI->GetEngineFactory(); }

CreateInterfaceFn CounterStrikeSharpMMPlugin::ServerFactory() { return g_SMAPI->GetServerFactory(); }

KHook::IKHook* CounterStrikeSharpMMPlugin::KHookInstance() { return KHook::__exported__khook; }

void CounterStrikeSharpMMPlugin::ConsolePrint(const char* message) { META_CONPRINT(message); }

const char* CounterStrikeSharpMMPlugin::GameDirectory() { return g_SMAPI->GetBaseDir(); }

void* CounterStrikeSharpMMPlugin::MetaFactory(const char* name) { return g_SMAPI->MetaFactory(name, nullptr, nullptr); }

HostMode CounterStrikeSharpMMPlugin::Mode() { return HostMode::Plugin; }

bool CounterStrikeSharpMMPlugin::IsMetamodLoaded() { return true; }

bool CounterStrikeSharpMMPlugin::Pause(char* error, size_t maxlen) { return true; }

bool CounterStrikeSharpMMPlugin::Unpause(char* error, size_t maxlen) { return true; }

const char* CounterStrikeSharpMMPlugin::GetLicense() { return "GNU GPLv3"; }

const char* CounterStrikeSharpMMPlugin::GetVersion() { return VERSION_STRING; }

const char* CounterStrikeSharpMMPlugin::GetDate() { return BUILD_TIMESTAMP; }

const char* CounterStrikeSharpMMPlugin::GetLogTag() { return "CSSHARP"; }

const char* CounterStrikeSharpMMPlugin::GetAuthor() { return "Roflmuffin"; }

const char* CounterStrikeSharpMMPlugin::GetDescription() { return "Counter Strike .NET Scripting Runtime"; }

const char* CounterStrikeSharpMMPlugin::GetName() { return "CounterStrikeSharp"; }

const char* CounterStrikeSharpMMPlugin::GetURL() { return "https://github.com/roflmuffin/CounterStrikeSharp"; }
} // namespace counterstrikesharp
