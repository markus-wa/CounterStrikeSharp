#include <doctest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "core/loader_status.h"

using namespace counterstrikesharp;

namespace {
// CS2's gameinfo.gi cut down (CRLF, tabs, Game_LowViolence, `game` keys outside SearchPaths), with extra lines above
// `Game csgo` as an operator adds them.
std::string Gameinfo(const std::string& extra)
{
    return "\"GameInfo\"\r\n{\r\n\tgame \t\t\"Counter-Strike 2\"\r\n\tFileSystem\r\n\t{\r\n\t\tSearchPaths\r\n\t\t{\r\n"
           "\t\t\tGame_LowViolence\tcsgo_lv // Perfect World content override\r\n\r\n" +
           extra +
           "\t\t\tGame\tcsgo\r\n\t\t\tGame\tcore\r\n\r\n\t\t\tMod\t\tcsgo\r\n\t\t}\r\n\t}\r\n"
           "\tMaterialSystem2\r\n\t{\r\n\t\tRenderModes\r\n\t\t{\r\n\t\t\t\"game\" \"Default\"\r\n\t\t\t\"game\" \"GBuffer\" // For "
           "Particle Shadows\r\n\t\t}\r\n\t}\r\n}\r\n";
}

const std::string css = "\t\t\tGame\tcsgo/addons/counterstrikesharp/proxy\r\n";
const std::string metamod = "\t\t\tGame\tcsgo/addons/metamod\r\n";
} // namespace

TEST_CASE("ParseGameinfo: where the CounterStrikeSharp line sits relative to Metamod's")
{
    CHECK(ParseGameinfo(Gameinfo(metamod + css).c_str()) == GameinfoLine::BelowMetamod);
    CHECK(ParseGameinfo(Gameinfo(css + metamod).c_str()) == GameinfoLine::AboveMetamod);
    CHECK(ParseGameinfo(Gameinfo(css).c_str()) == GameinfoLine::NoMetamodLine); // present, Metamod absent
    CHECK(ParseGameinfo(Gameinfo(metamod).c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo(Gameinfo("").c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo("") == GameinfoLine::Absent);
}

TEST_CASE("ParseGameinfo: KeyValues spellings")
{
    // Quoted, other case, trailing slash, LF only, no final newline.
    CHECK(ParseGameinfo("\"game\" \"csgo/addons/metamod/\"\n  GAME  \"CSGO/Addons/CounterStrikeSharp/Proxy\"") ==
          GameinfoLine::BelowMetamod);
    // Another path to the Proxy (e2e's proxy-unreachable).
    CHECK(ParseGameinfo(Gameinfo(metamod + "\t\t\tGame\tcsgo/addons/unreachable/counterstrikesharp/proxy\r\n").c_str()) ==
          GameinfoLine::BelowMetamod);
}

TEST_CASE("ParseGameinfo: what does not count")
{
    CHECK(ParseGameinfo(Gameinfo("//\t\t\tGame\tcsgo/addons/counterstrikesharp/proxy\r\n" + metamod).c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo(Gameinfo("\t\t\tGame// csgo/addons/counterstrikesharp/proxy\r\n").c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo(Gameinfo("\t\t\tMod\tcsgo/addons/counterstrikesharp/proxy\r\n").c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo(Gameinfo("\t\t\tGame\tcsgo/addons/mycounterstrikesharp/proxy\r\n").c_str()) == GameinfoLine::Absent);
    CHECK(ParseGameinfo(Gameinfo("\t\t\tGame\tcsgo/addons/counterstrikesharp/proxy/bin\r\n").c_str()) == GameinfoLine::Absent);
    // Only the first of each counts.
    CHECK(ParseGameinfo(Gameinfo(metamod + css + metamod).c_str()) == GameinfoLine::BelowMetamod);
}

TEST_CASE("LoaderReason and LoaderWarning: Plugin Mode without the line is informational only")
{
    CHECK(std::string(LoaderReason(false, true, GameinfoLine::Absent)).find("Proxy Mode is opt-in") != std::string::npos);
    CHECK(LoaderWarning(GameinfoLine::Absent) == nullptr);
    CHECK(LoaderWarning(GameinfoLine::BelowMetamod) == nullptr);
    CHECK(LoaderWarning(GameinfoLine::NoMetamodLine) == nullptr);
    CHECK(LoaderWarning(GameinfoLine::AboveMetamod) != nullptr);
    CHECK(std::string(LoaderReason(true, false, GameinfoLine::AboveMetamod)).find("Metamod and its plugins are not loaded") !=
          std::string::npos);
    CHECK(std::string(LoaderReason(true, false, GameinfoLine::NoMetamodLine)) == "the Proxy runs the core without Metamod");
}

TEST_CASE("FormatLoaderStatus: one line")
{
    char line[512];
    FormatLoaderStatus({ "none", -1, GameinfoLine::Unknown, "why", 2, 0 }, line, sizeof(line));
    CHECK(std::string(line) == "Loader status: mode=none metamod=unknown gameinfo=unknown proxy_abi=2 core_abi=0: why");
    FormatLoaderStatus({ "proxy", 0, GameinfoLine::NoMetamodLine, "why", 2, 2 }, line, sizeof(line));
    CHECK(std::string(line) == "Loader status: mode=proxy metamod=no gameinfo=no_metamod_line proxy_abi=2 core_abi=2: why");
}

TEST_CASE("WriteLoaderStatus: <root>/status/loader.json is JSON, unknowns null")
{
    const auto root = std::filesystem::temp_directory_path() / "css-loader-status-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directory(root);
    const auto read = [&] {
        std::ifstream file(root / "status" / "loader.json");
        return nlohmann::json::parse(file);
    };

    // Creates status/.
    REQUIRE(WriteLoaderStatus(root.string().c_str(), { "plugin", 1, GameinfoLine::BelowMetamod, "a \"quoted\\\" \n reason", 0, 2 }));
    auto json = read();
    CHECK(json["mode"] == "plugin");
    CHECK(json["metamod_loaded"] == true);
    CHECK(json["gameinfo_line"] == "below_metamod");
    CHECK(json["reason"] == "a \"quoted\\\" \n reason");
    CHECK(json["proxy_abi_version"].is_null());
    CHECK(json["core_abi_version"] == 2);
    CHECK(json["time"].get<long long>() > 0);

    // status/ exists already: the file is replaced.
    REQUIRE(WriteLoaderStatus(root.string().c_str(), { "none", -1, GameinfoLine::Unknown, "r", 2, 999 }));
    json = read();
    CHECK(json["mode"] == "none");
    CHECK(json["metamod_loaded"].is_null());
    CHECK(json["gameinfo_line"].is_null());
    CHECK(json["core_abi_version"] == 999);
    CHECK_FALSE(std::filesystem::exists(root / "status" / "loader.json.tmp")); // renamed over loader.json

    std::filesystem::remove_all(root);
    CHECK_FALSE(WriteLoaderStatus(root.string().c_str(), { "plugin", 1, GameinfoLine::Absent, "r", 0, 2 })); // no root
}
