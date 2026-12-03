#include <doctest.h>

#include <string>

#include "proxy/strip_components.h"

using counterstrikesharp::StripComponents;

namespace {
std::string Strip(std::string path, int count, bool expected = true)
{
    CHECK(StripComponents(path.data(), count) == expected);
    return path.c_str();
}
} // namespace

TEST_CASE("StripComponents finds csgo/ from the Proxy, as the engine names it")
{
    const std::string proxy = "/srv/game/csgo/addons/counterstrikesharp/bin/linuxsteamrt64/libserver.so";
    CHECK(Strip(proxy, 1) == "/srv/game/csgo/addons/counterstrikesharp/bin/linuxsteamrt64");
    CHECK(Strip(proxy, 5) == "/srv/game/csgo");
}

TEST_CASE("StripComponents takes repeated slashes as one separator, as Metamod's loader names the Proxy")
{
    const std::string proxy = "/srv/game/bin/linuxsteamrt64/../../csgo/addons/counterstrikesharp/bin/linuxsteamrt64//libserver.so";
    CHECK(Strip(proxy, 1) == "/srv/game/bin/linuxsteamrt64/../../csgo/addons/counterstrikesharp/bin/linuxsteamrt64");
    CHECK(Strip(proxy, 5) == "/srv/game/bin/linuxsteamrt64/../../csgo");
}

TEST_CASE("StripComponents refuses a path with too few components")
{
    Strip("/libserver.so", 1, false);
    Strip("//libserver.so", 1, false);
    Strip("libserver.so", 1, false);
    Strip("/a/b", 2, false);
}
