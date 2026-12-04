#pragma once

// The boot checker's facts (spec D, Boot checker and status): how CounterStrikeSharp was loaded and why, as one log line
// and the status file <root>/status/loader.json. The core reports them at start, the Proxy when it cannot start the
// core. Read-only towards the install: nothing here writes gameinfo.gi.
//
// libc only, header only: the Proxy includes it (core/host.h's constraints).
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace counterstrikesharp {

// Where gameinfo.gi lists CounterStrikeSharp's `Game` line (a path ending in counterstrikesharp/proxy) relative to
// Metamod's (ending in addons/metamod). Above Metamod's, the engine loads the Proxy as the game DLL and Metamod never loads.
enum class GameinfoLine
{
    Unknown, // gameinfo.gi not read
    Absent,
    NoMetamodLine, // present, Metamod's line is not
    AboveMetamod,
    BelowMetamod,
};

// The JSON and log name; null for Unknown.
inline const char* GameinfoLineName(GameinfoLine line)
{
    switch (line)
    {
        case GameinfoLine::Absent:
            return "absent";
        case GameinfoLine::NoMetamodLine:
            return "no_metamod_line";
        case GameinfoLine::AboveMetamod:
            return "above_metamod";
        case GameinfoLine::BelowMetamod:
            return "below_metamod";
        default:
            return nullptr;
    }
}

namespace loader_status_detail {

inline bool IsBlank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
inline bool CommentAt(const char* p, const char* end) { return p + 1 < end && p[0] == '/' && p[1] == '/'; }

// The next KeyValues token of a line at p, quoted or bare, up to a `//` comment; its length is 0 at the line's end.
inline const char* NextToken(const char*& p, const char* end, size_t& length)
{
    while (p < end && IsBlank(*p))
        ++p;
    if (p == end || CommentAt(p, end))
    {
        length = 0;
        return p;
    }
    const bool quoted = *p == '"';
    const char* start = quoted ? ++p : p;
    while (p < end && (quoted ? *p != '"' : !IsBlank(*p) && !CommentAt(p, end)))
        ++p;
    length = static_cast<size_t>(p - start);
    if (quoted && p < end) ++p;
    return start;
}

inline bool EqualsIgnoreCase(const char* a, const char* b, size_t length)
{
    for (size_t i = 0; i < length; ++i)
        if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// Whether the path (trailing slashes ignored) ends in suffix's whole components.
inline bool PathEndsWith(const char* path, size_t length, const char* suffix)
{
    while (length > 0 && (path[length - 1] == '/' || path[length - 1] == '\\'))
        --length;
    const size_t suffixLength = strlen(suffix);
    if (length < suffixLength || !EqualsIgnoreCase(path + length - suffixLength, suffix, suffixLength)) return false;
    return length == suffixLength || path[length - suffixLength - 1] == '/' || path[length - suffixLength - 1] == '\\';
}

} // namespace loader_status_detail

// Where gameinfo.gi's text lists CounterStrikeSharp's line relative to Metamod's (the first of each).
// shortcut: any `Game` key counts, inside SearchPaths or not; parse the KeyValues tree if another block ever uses `Game`.
inline GameinfoLine ParseGameinfo(const char* text)
{
    using namespace loader_status_detail;
    int css = 0, metamod = 0;
    for (int number = 1; *text; ++number)
    {
        const char* end = strchr(text, '\n');
        if (!end) end = text + strlen(text);
        const char* p = text;
        size_t keyLength, valueLength;
        const char* key = NextToken(p, end, keyLength);
        const char* value = NextToken(p, end, valueLength);
        if (keyLength == 4 && EqualsIgnoreCase(key, "game", 4))
        {
            if (!css && PathEndsWith(value, valueLength, "counterstrikesharp/proxy")) css = number;
            if (!metamod && PathEndsWith(value, valueLength, "addons/metamod")) metamod = number;
        }
        text = *end ? end + 1 : end;
    }
    if (!css) return GameinfoLine::Absent;
    if (!metamod) return GameinfoLine::NoMetamodLine;
    return css < metamod ? GameinfoLine::AboveMetamod : GameinfoLine::BelowMetamod;
}

struct LoaderStatus
{
    const char* mode; // "plugin", "proxy", or "none": the Proxy could not start the core
    int metamodLoaded; // 1, 0, or -1: unknown (the Proxy cannot tell)
    GameinfoLine gameinfoLine;
    const char* reason;
    int proxyAbiVersion; // 0: no Proxy runs the core
    int coreAbiVersion; // 0: unknown (no core answered)
};

// Why the core runs in this mode, from the facts the core knows at start.
inline const char* LoaderReason(bool proxyMode, bool metamodLoaded, GameinfoLine line)
{
    if (!proxyMode)
    {
        if (line == GameinfoLine::Unknown) return "gameinfo.gi could not be read, running as a Metamod plugin";
        if (line == GameinfoLine::Absent)
            return "no CounterStrikeSharp line in gameinfo.gi, running as a Metamod plugin (Proxy Mode is opt-in)";
        return "gameinfo.gi has the CounterStrikeSharp line but the Proxy does not run the core (see its log line), running "
               "as a Metamod plugin";
    }
    if (metamodLoaded) return "the Proxy runs the core, Metamod loaded and handed over its API";
    if (line == GameinfoLine::AboveMetamod)
        return "the CounterStrikeSharp line is above Metamod's in gameinfo.gi: Metamod and its plugins are not loaded";
    if (line == GameinfoLine::BelowMetamod)
        return "gameinfo.gi has Metamod's line but Metamod (or the Bootstrap) is not loaded: Metamod plugins and MetaFactory are "
               "unavailable";
    return "the Proxy runs the core without Metamod";
}

// The warning for a CounterStrikeSharp line above Metamod's, or null.
inline const char* LoaderWarning(GameinfoLine line)
{
    return line == GameinfoLine::AboveMetamod
               ? "gameinfo.gi lists the CounterStrikeSharp line above Metamod's, so Metamod and ALL its plugins do not load: "
                 "move `Game csgo/addons/counterstrikesharp/proxy` below `Game csgo/addons/metamod`"
               : nullptr;
}

// The log line, e.g. `Loader status: mode=proxy metamod=no gameinfo=no_metamod_line proxy_abi=4 core_abi=4: <reason>`.
inline void FormatLoaderStatus(const LoaderStatus& status, char* buffer, size_t maxlen)
{
    const char* gameinfo = GameinfoLineName(status.gameinfoLine);
    snprintf(buffer, maxlen, "Loader status: mode=%s metamod=%s gameinfo=%s proxy_abi=%d core_abi=%d: %s", status.mode,
             status.metamodLoaded < 0 ? "unknown"
             : status.metamodLoaded   ? "yes"
                                      : "no",
             gameinfo ? gameinfo : "unknown", status.proxyAbiVersion, status.coreAbiVersion, status.reason);
}

// The status file, relative to CounterStrikeSharp's root directory (addons/counterstrikesharp, or +css_basepath's).
constexpr const char* kLoaderStatusFile = "status/loader.json";

// Replaces <root>/status/loader.json, creating status/, with status as one JSON object (the contract for panels):
//   mode               "plugin", "proxy", or "none" (the Proxy could not start the core)
//   metamod_loaded     true, false, or null (unknown: written by the Proxy)
//   gameinfo_line      "absent", "no_metamod_line", "above_metamod", "below_metamod", or null (not read)
//   reason             why, as in the log line
//   proxy_abi_version  null when no Proxy runs the core
//   core_abi_version   null when no core answered
//   time               when it was written (Unix seconds; older than the server's start means this boot reported nothing)
// Written to loader.json.tmp and renamed over it, so a reader never sees a partial file. False when it cannot be written.
inline bool WriteLoaderStatus(const char* root, const LoaderStatus& status)
{
    char path[4096], temporary[4096]; // PATH_MAX, which Windows lacks
    if (snprintf(path, sizeof(path), "%s/status", root) >= static_cast<int>(sizeof(path))) return false;
#ifdef _WIN32
    const int made = _mkdir(path);
#else
    const int made = mkdir(path, 0755);
#endif
    if (made != 0 && errno != EEXIST) return false;
    if (snprintf(path, sizeof(path), "%s/%s", root, kLoaderStatusFile) >= static_cast<int>(sizeof(path)) ||
        snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= static_cast<int>(sizeof(temporary)))
        return false;
    FILE* file = fopen(temporary, "w");
    if (!file) return false;
    const auto number = [file](int value) {
        value ? fprintf(file, "%d", value) : fputs("null", file);
    };
    const char* gameinfo = GameinfoLineName(status.gameinfoLine);
    fprintf(file, "{\"mode\":\"%s\",\"metamod_loaded\":%s,\"gameinfo_line\":", status.mode,
            status.metamodLoaded < 0 ? "null"
            : status.metamodLoaded   ? "true"
                                     : "false");
    gameinfo ? fprintf(file, "\"%s\"", gameinfo) : fputs("null", file);
    fputs(",\"reason\":\"", file);
    for (const char* c = status.reason; *c; ++c)
    {
        if (*c == '"' || *c == '\\') fprintf(file, "\\%c", *c);
        else if (static_cast<unsigned char>(*c) < 0x20)
            fprintf(file, "\\u%04x", *c);
        else
            fputc(*c, file);
    }
    fputs("\",\"proxy_abi_version\":", file);
    number(status.proxyAbiVersion);
    fputs(",\"core_abi_version\":", file);
    number(status.coreAbiVersion);
    fprintf(file, ",\"time\":%lld}\n", static_cast<long long>(time(nullptr)));
    if (fclose(file) != 0)
    {
        remove(temporary);
        return false;
    }
#ifdef _WIN32
    // shortcut: Windows' rename does not replace, so a reader can miss the file for a moment; use MoveFileEx with
    // MOVEFILE_REPLACE_EXISTING when Windows panels poll it during boot.
    remove(path);
#endif
    return rename(temporary, path) == 0;
}

} // namespace counterstrikesharp
