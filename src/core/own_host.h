#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "core/host.h"

namespace counterstrikesharp {

// The own host (Proxy Mode, Linux): the core's Host when the Proxy loaded it, built from the Proxy's services. Factories
// from the Proxy, console print through tier0's Msg (resolved at runtime), CounterStrikeSharp's own KHook instance
// (core/own_khook.h), Metamod's API only while the Bootstrap has handed it over. Created on the first call and never
// destroyed: the core keeps pointing at its host.
IHost& OwnHost(const ProxyServices& services);

// Undoes what the Proxy's `Game` line does to the engine's search paths, as Metamod does for its own line: the Proxy's
// directory leaves every search path, and the default write path (SourceTV demos, writeid) becomes the first remaining
// GAME path, csgo. Call once in Proxy Mode, before the core starts. Fails soft: one console line either way, and on a
// failure the search paths stay as they are. console.log stays where -condebug opened it, before this (as with Metamod).
void ResetOwnWritePath(const ProxyServices& services);

// The path IDs Metamod takes its own directory out of (core/provider/source2/provider_source2.cpp, Notify_DLLInit_Pre).
inline constexpr const char* kWritePathResetIds[] = {
    "ADDONS", "CONTENT",  "CONTENTADDONS", "CONTENTROOT",       "EXECUTABLE_PATH",   "GAME", "GAMEBIN", "GAMEROOT",
    "MOD",    "PLATFORM", "SHADER_SOURCE", "SHADER_SOURCE_MOD", "SHADER_SOURCE_ROOT"
};

// One search path of the engine's file system: a directory under a path ID.
struct SearchPath
{
    std::string pathId;
    std::string path;
};

// What ResetOwnWritePath changes: the search paths that leave, and the new default write path.
struct WritePathReset
{
    std::vector<SearchPath> remove;
    std::string defaultWritePath;
};

// What every search path the Proxy's `Game` line adds contains: "/addons/<name>/proxy/", from the core library's path
// (<csgo>/addons/<name>/bin/linuxsteamrt64/<library>, the inverse of the Proxy's LoadServer). Empty for another layout.
inline std::string ProxySearchPathMarker(const std::filesystem::path& coreLibrary)
{
    const std::filesystem::path name = coreLibrary.parent_path().parent_path().parent_path();
    if (name.parent_path().filename() != "addons" || name.filename().empty()) return {};
    return "/addons/" + name.filename().string() + "/proxy/";
}

// Metamod's fix-up for its own `Game` line, as data, for the Proxy's: of searchPaths (the engine's, in its order), the
// ones that contain marker (as Metamod's contain "metamod": the Proxy's directory, its bin/ and its content and shader
// counterparts) leave, and the first GAME path that stays and is not Metamod's directory becomes the default write path.
// Metamod's directory is skipped because Metamod's own fix-up did not run when its line is there but its core is not
// (missing or broken after a game update) or when the Proxy's line is above Metamod's. Nothing (both empty) when no
// search path contains marker or no GAME path would be left to write to.
inline WritePathReset PlanWritePathReset(const std::vector<SearchPath>& searchPaths, const std::string& marker)
{
    WritePathReset reset;
    for (const SearchPath& searchPath : searchPaths)
    {
        const std::string path = searchPath.path.ends_with('/') ? searchPath.path : searchPath.path + "/";
        if (!marker.empty() && path.find(marker) != std::string::npos) reset.remove.push_back(searchPath);
        else if (searchPath.pathId == "GAME" && reset.defaultWritePath.empty() && path.find("/addons/metamod/") == std::string::npos)
            reset.defaultWritePath = searchPath.path;
    }
    if (reset.remove.empty() || reset.defaultWritePath.empty()) return {};
    return reset;
}

// The Metamod host whose MetaFactory the own host answers with (ICore::AttachMetamod), or null.
void SetOwnHostMetamod(IHost* metamodHost);

// Drives core's level start/end on the own host from the "game" loop mode, as Metamod's provider does for the Metamod
// host. Call once the core started (it hooks through the core's KHook instance and Slot Bindings) and before the
// server's Init registers the loop mode. Its hooks go with the core's at Stop (HookSet::ClearAll).
void HookOwnLevelEvents(ICore& core);

} // namespace counterstrikesharp
