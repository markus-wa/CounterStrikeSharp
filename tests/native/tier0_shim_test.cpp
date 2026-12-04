#include <doctest.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/tier0_shim.h"

using namespace counterstrikesharp::tier0;

namespace {
int fallbackCode;
int exportA;
int exportB2;

void* FakeLookup(const char* name)
{
    static const std::map<std::string, void*> exports{ { "A", &exportA }, { "B2", &exportB2 } };
    const auto found = exports.find(name);
    return found != exports.end() ? found->second : nullptr;
}
} // namespace

TEST_CASE("tier0 shim: rows resolve by their first name, an alternative name, their fallback, or not at all")
{
    const std::vector<Row> rows{
        { { "A" } }, { { "B1", "B2" } }, { { "Msg" }, true }, { { "_Z21ThreadAtomicNotifyOnePKj", "_Z21ThreadAtomicNotifyOnePj" } }
    };

    const auto resolutions = Resolve(rows, { nullptr, nullptr, &fallbackCode, nullptr }, FakeLookup);

    CHECK(resolutions[0].outcome == Outcome::Resolved);
    CHECK(resolutions[0].address == &exportA);
    CHECK(resolutions[1].outcome == Outcome::Alternative);
    CHECK(std::string(resolutions[1].name) == "B2");
    CHECK(resolutions[1].address == &exportB2);
    CHECK(resolutions[2].outcome == Outcome::Fallback);
    CHECK(resolutions[2].address == &fallbackCode);
    CHECK(resolutions[3].outcome == Outcome::Missing);
    CHECK(resolutions[3].address == nullptr);

    CHECK(FormatCarried(rows, resolutions) ==
          std::vector<std::string>{ "tier0 B1: resolved by alternative name B2",
                                    "tier0 Msg: not exported by libtier0.so (tried Msg), using own fallback" });
    CHECK(FormatMissing(rows, resolutions) ==
          "CounterStrikeSharp cannot start: libtier0.so does not export ThreadAtomicNotifyOne(unsigned int const*) (tried "
          "_Z21ThreadAtomicNotifyOnePKj, _Z21ThreadAtomicNotifyOnePj), which have no fallback");
}

TEST_CASE("tier0 shim: nothing is carried or missing when every row resolves by its first name")
{
    const auto& rows = Rows();
    const auto resolutions = Resolve(rows, std::vector<void*>(rows.size()), [](const char*) -> void* {
        return &exportA;
    });

    CHECK(FormatCarried(rows, resolutions).empty());
    CHECK(FormatMissing(rows, resolutions).empty());
}

TEST_CASE("tier0 shim: the table names each symbol once and keeps g_pMemAlloc without fallback")
{
    std::set<std::string> names;
    std::size_t count = 0;
    for (const auto& row : Rows())
    {
        REQUIRE_FALSE(row.names.empty());
        for (const char* name : row.names)
        {
            names.insert(name);
            count++;
        }
    }
    CHECK(names.size() == count);
    CHECK(names.count("g_pMemAlloc") == 1);
    for (const auto& row : Rows())
        if (std::string(row.names[0]) == "g_pMemAlloc") CHECK_FALSE(row.hasFallback);
}

TEST_CASE("tier0 shim: a channel that falls back takes the logging functions with it, never tier0 with channel -1")
{
    const auto& rows = Rows();
    std::vector<void*> fallbacks(rows.size(), &fallbackCode);
    const auto resolutions = Resolve(rows, fallbacks, [](const char* name) -> void* {
        return std::string(name) == "LOG_CONSOLE" ? nullptr : &exportA;
    });

    std::map<std::string, Resolution> byName;
    for (std::size_t i = 0; i < rows.size(); i++)
        byName[rows[i].names[0]] = resolutions[i];
    for (const std::string row : { "LOG_CONSOLE", "LOG_GENERAL", "LoggingSystem_Log", "LoggingSystem_IsChannelEnabled" })
    {
        CAPTURE(row);
        CHECK(byName[row].address == &fallbackCode);
    }
    CHECK(byName["Msg"].address == &exportA);

    CHECK(FormatCarried(rows, resolutions) ==
          std::vector<std::string>{
              "tier0 LoggingSystem_Log: exported, but using own fallback because another row of the logging group does",
              "tier0 LoggingSystem_IsChannelEnabled: exported, but using own fallback because another row of the logging group "
              "does",
              "tier0 LOG_CONSOLE: not exported by libtier0.so (tried LOG_CONSOLE), using own fallback",
              "tier0 LOG_GENERAL: exported, but using own fallback because another row of the logging group does" });
}
