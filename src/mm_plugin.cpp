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

#define VERSION_STRING  "v" SEMVER " @ " GITHUB_SHA
#define BUILD_TIMESTAMP __DATE__ " " __TIME__

PLUGIN_EXPOSE(CounterStrikeSharpMMPlugin, counterstrikesharp::gPlugin);

namespace counterstrikesharp {

CounterStrikeSharpMMPlugin gPlugin;

bool CounterStrikeSharpMMPlugin::Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late)
{
    PLUGIN_SAVEVARS();
    if (!KHook::__exported__khook)
    {
        snprintf(error, maxlen, "CounterStrikeSharp requires Metamod with KHook (plugin API 18)");
        return false;
    }
    ismm->AddListener(this, this);
    return m_core.Start(*this, error, maxlen);
}

bool CounterStrikeSharpMMPlugin::Unload(char* error, size_t maxlen)
{
    m_core.Stop();
    return true;
}

void CounterStrikeSharpMMPlugin::AllPluginsLoaded() { m_core.OnAllPluginsLoaded(); }

void CounterStrikeSharpMMPlugin::OnLevelInit(
    char const* pMapName, char const* pMapEntities, char const* pOldLevel, char const* pLandmarkName, bool loadGame, bool background)
{
    m_core.OnLevelStart(pMapName);
}

void CounterStrikeSharpMMPlugin::OnLevelShutdown() { m_core.OnLevelEnd(); }

void* CounterStrikeSharpMMPlugin::FindInterface(Factory factory, const char* name, bool anyVersion)
{
    const CreateInterfaceFn fn = factory == Factory::Server ? g_SMAPI->GetServerFactory() : g_SMAPI->GetEngineFactory();
    return g_SMAPI->VInterfaceMatch(fn, name, anyVersion ? 0 : -1);
}

KHook::IKHook* CounterStrikeSharpMMPlugin::KHookInstance() { return KHook::__exported__khook; }

void CounterStrikeSharpMMPlugin::ConsolePrint(const char* message) { META_CONPRINT(message); }

const char* CounterStrikeSharpMMPlugin::GameDirectory() { return g_SMAPI->GetBaseDir(); }

void* CounterStrikeSharpMMPlugin::MetaFactory(const char* name) { return g_SMAPI->MetaFactory(name, nullptr, nullptr); }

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
