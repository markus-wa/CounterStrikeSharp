#include <doctest.h>

#include <string>

#include "proxy/argument_matcher.h"

using counterstrikesharp::ArgumentMatcher;

namespace {
// args as /proc/self/cmdline holds them: each argument NUL-terminated (std::string keeps the embedded NULs).
bool Has(const std::string& args, const char* name = "-css_fail_closed")
{
    ArgumentMatcher matcher(name);
    for (char c : args)
        matcher.Feed(c);
    return matcher.Found();
}
} // namespace

using namespace std::string_literals;

TEST_CASE("ArgumentMatcher finds the argument anywhere on the command line")
{
    CHECK(Has("./cs2\0-dedicated\0-css_fail_closed\0+map\0de_dust2\0"s));
    CHECK(Has("./cs2\0-css_fail_closed\0"s));
    CHECK(Has("-css_fail_closed\0-dedicated\0"s));
}

TEST_CASE("ArgumentMatcher ignores case, as the engine's FindParm") { CHECK(Has("./cs2\0-CSS_Fail_Closed\0"s)); }

TEST_CASE("ArgumentMatcher matches whole arguments only")
{
    CHECK_FALSE(Has("./cs2\0-dedicated\0+map\0de_dust2\0"s));
    CHECK_FALSE(Has("./cs2\0-css_fail_closed2\0"s));
    CHECK_FALSE(Has("./cs2\0-css_fail_close\0"s));
    CHECK_FALSE(Has("./cs2\0x-css_fail_closed\0"s));
    CHECK_FALSE(Has("./cs2\0+css_fail_closed\0"s));
    CHECK_FALSE(Has("./cs2\0+hostname\0-css_fail_closed is on\0"s));
    CHECK_FALSE(Has(""s));
    CHECK_FALSE(Has("\0\0"s));
}

TEST_CASE("ArgumentMatcher needs the argument's terminating NUL")
{
    CHECK_FALSE(Has("./cs2\0-css_fail_closed"s));
    CHECK(Has("./cs2\0-css_fail_closed"s + '\0'));
}

TEST_CASE("ArgumentMatcher keeps a match once found") { CHECK(Has("-css_fail_closed\0-css_fail_closed2\0-x\0"s)); }

namespace {
// The value after name, as CommandLine()->ParmValue reads it, or the default.
std::string Value(const std::string& args, size_t size = 64)
{
    char value[64] = "/default";
    ArgumentMatcher matcher("+css_basepath", value, size);
    for (char c : args)
        matcher.Feed(c);
    return value;
}
} // namespace

TEST_CASE("ArgumentMatcher keeps the argument after the first match")
{
    CHECK(Value("./cs2\0+css_basepath\0/addons/css2\0+map\0de_dust2\0"s) == "/addons/css2");
    CHECK(Value("./cs2\0+CSS_BasePath\0/a\0+css_basepath\0/b\0"s) == "/a");
    CHECK(Value("./cs2\0+css_basepath\0\0"s).empty());
    CHECK(Value("./cs2\0+css_basepath\0/abcdef\0"s, 4) == "/ab");
    // No value, or no match: the default stays.
    CHECK(Value("./cs2\0+css_basepath\0"s) == "/default");
    CHECK(Value("./cs2\0-dedicated\0/x\0"s) == "/default");
}
