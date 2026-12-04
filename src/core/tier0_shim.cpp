/*
 *  This file is part of CounterStrikeSharp.
 *  CounterStrikeSharp is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  CounterStrikeSharp is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with CounterStrikeSharp.  If not, see <https://www.gnu.org/licenses/>. *
 */

#include "core/tier0_shim.h"

#include <cstdlib>

#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace counterstrikesharp::tier0 {

namespace {
#define CSSHARP_TIER0_HAS_FALLBACK           1
#define CSSHARP_TIER0_HAS_NONE               0
#define CSSHARP_TIER0_HAS_LOGGING            1
#define CSSHARP_TIER0_GROUP_FALLBACK         nullptr
#define CSSHARP_TIER0_GROUP_NONE             nullptr
#define CSSHARP_TIER0_GROUP_LOGGING          "logging"
#define CSSHARP_TIER0_ROW(id, fallback, ...) Row{ { __VA_ARGS__ }, CSSHARP_TIER0_HAS_##fallback != 0, CSSHARP_TIER0_GROUP_##fallback },

std::string Readable(const char* name)
{
    std::string text = name;
#if __has_include(<cxxabi.h>)
    int status = 0;
    if (char* demangled = text.rfind("_Z", 0) == 0 ? abi::__cxa_demangle(name, nullptr, nullptr, &status) : nullptr)
    {
        text = demangled;
        std::free(demangled);
    }
#endif
    return text;
}

std::string Tried(const Row& row)
{
    std::string tried;
    for (const char* name : row.names)
        tried += (tried.empty() ? "" : ", ") + std::string(name);
    return tried;
}
} // namespace

const std::vector<Row>& Rows()
{
    static const std::vector<Row> rows{ CSSHARP_TIER0_FUNCTIONS(CSSHARP_TIER0_ROW) CSSHARP_TIER0_DATA(CSSHARP_TIER0_ROW) };
    return rows;
}

std::vector<Resolution> Resolve(const std::vector<Row>& rows, const std::vector<void*>& fallbacks, const Lookup& lookup)
{
    std::vector<Resolution> resolutions(rows.size());
    for (std::size_t i = 0; i < rows.size(); i++)
    {
        auto& resolution = resolutions[i];
        for (std::size_t n = 0; n < rows[i].names.size() && resolution.address == nullptr; n++)
        {
            resolution.address = lookup(rows[i].names[n]);
            resolution.name = rows[i].names[n];
            resolution.outcome = n == 0 ? Outcome::Resolved : Outcome::Alternative;
        }
        if (resolution.address != nullptr) continue;
        resolution.name = nullptr;
        resolution.address = rows[i].hasFallback ? fallbacks[i] : nullptr;
        resolution.outcome = resolution.address != nullptr ? Outcome::Fallback : Outcome::Missing;
    }
    for (std::size_t i = 0; i < rows.size(); i++)
    {
        if (rows[i].group == nullptr || resolutions[i].outcome != Outcome::Fallback) continue;
        for (std::size_t j = 0; j < rows.size(); j++)
            if (rows[j].group != nullptr && std::string_view(rows[j].group) == rows[i].group && resolutions[j].name != nullptr)
                resolutions[j] = { Outcome::Grouped, nullptr, fallbacks[j] };
    }
    return resolutions;
}

std::vector<std::string> FormatCarried(const std::vector<Row>& rows, const std::vector<Resolution>& resolutions)
{
    std::vector<std::string> lines;
    for (std::size_t i = 0; i < rows.size(); i++)
    {
        const std::string symbol = Readable(rows[i].names[0]);
        if (resolutions[i].outcome == Outcome::Alternative)
            lines.push_back("tier0 " + symbol + ": resolved by alternative name " + resolutions[i].name);
        else if (resolutions[i].outcome == Outcome::Fallback)
            lines.push_back("tier0 " + symbol + ": not exported by libtier0.so (tried " + Tried(rows[i]) + "), using own fallback");
        else if (resolutions[i].outcome == Outcome::Grouped)
            lines.push_back("tier0 " + symbol + ": exported, but using own fallback because another row of the " + rows[i].group +
                            " group does");
    }
    return lines;
}

std::string FormatMissing(const std::vector<Row>& rows, const std::vector<Resolution>& resolutions)
{
    std::string missing;
    for (std::size_t i = 0; i < rows.size(); i++)
        if (resolutions[i].outcome == Outcome::Missing)
            missing += (missing.empty() ? "" : "; ") + Readable(rows[i].names[0]) + " (tried " + Tried(rows[i]) + ")";
    if (missing.empty()) return missing;
    return "CounterStrikeSharp cannot start: libtier0.so does not export " + missing + ", which have no fallback";
}

BootReport& Boot()
{
    static BootReport report;
    return report;
}

} // namespace counterstrikesharp::tier0
