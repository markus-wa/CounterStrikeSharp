// The tier0 shim (core/tier0_shim.h) against real libtier0.so files. Local only, skipped when absent:
//  - game builds from the build archive (~/dev/cs2-builds, or $CSSHARP_BUILD_ARCHIVE);
//  - SDK stubs of past tier0 versions: CSSHARP_TIER0_STUBS=<dir of libtier0*.so> ./native_tests -tc="archive: tier0*" -s
#include <doctest.h>

#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <type_traits>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "build_archive.h"
#include "core/tier0_own.h"
#include "core/tier0_shim.h"

using namespace counterstrikesharp;

namespace {
constexpr const char* kNewestBuild = "1.42.0.1";

// The names a shared object exports (its defined .dynsym entries).
std::set<std::string> Exports(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    const std::string image{ std::istreambuf_iterator<char>(in), {} };
    const auto* header = reinterpret_cast<const Elf64_Ehdr*>(image.data());
    REQUIRE(image.size() > sizeof(Elf64_Ehdr));
    REQUIRE(std::memcmp(header->e_ident, ELFMAG, SELFMAG) == 0);
    const auto* sections = reinterpret_cast<const Elf64_Shdr*>(image.data() + header->e_shoff);
    std::set<std::string> names;
    for (int i = 0; i < header->e_shnum; i++)
    {
        if (sections[i].sh_type != SHT_DYNSYM) continue;
        const char* strings = image.data() + sections[sections[i].sh_link].sh_offset;
        const auto* symbols = reinterpret_cast<const Elf64_Sym*>(image.data() + sections[i].sh_offset);
        for (std::size_t s = 0; s < sections[i].sh_size / sizeof(Elf64_Sym); s++)
            if (symbols[s].st_shndx != SHN_UNDEF) names.insert(strings + symbols[s].st_name);
    }
    return names;
}

// The function a symbol names, without its parameters ("CUtlBuffer::CUtlBuffer"): a re-mangling keeps it.
std::string Family(const std::string& name)
{
    int status = 0;
    char* demangled = name.rfind("_Z", 0) == 0 ? abi::__cxa_demangle(name.c_str(), nullptr, nullptr, &status) : nullptr;
    if (demangled == nullptr) return name;
    std::string family = demangled;
    std::free(demangled);
    return family.substr(0, family.find('('));
}

std::vector<tier0::Resolution> ResolveAgainst(const std::set<std::string>& exports)
{
    std::vector<void*> fallbacks;
    for (const auto& row : tier0::Rows())
        fallbacks.push_back(row.hasFallback ? const_cast<char*>("own") : nullptr);
    return tier0::Resolve(tier0::Rows(), fallbacks, [&](const char* name) -> void* {
        return exports.count(name) ? const_cast<char*>(name) : nullptr;
    });
}

std::vector<std::filesystem::path> Stubs()
{
    std::vector<std::filesystem::path> stubs;
    const char* dir = std::getenv("CSSHARP_TIER0_STUBS");
    if (dir == nullptr) return stubs;
    for (const auto& entry : std::filesystem::directory_iterator(dir))
        if (entry.path().extension() == ".so" && entry.path().filename().string().rfind("libtier0", 0) == 0) stubs.push_back(entry.path());
    std::sort(stubs.begin(), stubs.end());
    return stubs;
}
} // namespace

TEST_CASE("archive: tier0 every row resolves by its first name on the newest game build")
{
    const auto tier0 = generator::FindArchivedModule(generator::DefaultArchiveRoot(), kNewestBuild, "tier0");
    if (!tier0 || tier0->extension() != ".so") return;
    const auto resolutions = ResolveAgainst(Exports(*tier0));
    for (std::size_t i = 0; i < resolutions.size(); i++)
    {
        INFO(tier0::Rows()[i].names[0]);
        CHECK(resolutions[i].outcome == tier0::Outcome::Resolved);
    }
}

TEST_CASE("archive: tier0 rows without fallback resolve on every past tier0 that has their function")
{
    std::vector<std::filesystem::path> files = Stubs();
    for (const char* build : { "1.41.9.7", kNewestBuild })
        if (auto tier0 = generator::FindArchivedModule(generator::DefaultArchiveRoot(), build, "tier0");
            tier0 && tier0->extension() == ".so")
            files.push_back(*tier0);
    if (files.empty()) return;

    std::set<std::string> alternatives;
    for (const auto& file : files)
    {
        const auto exports = Exports(file);
        std::set<std::string> families;
        for (const auto& name : exports)
            families.insert(Family(name));
        const auto resolutions = ResolveAgainst(exports);
        for (std::size_t i = 0; i < resolutions.size(); i++)
        {
            const auto& row = tier0::Rows()[i];
            const std::string context = file.filename().string() + ": " + std::string(row.names[0]);
            INFO(context);
            if (resolutions[i].outcome == tier0::Outcome::Alternative) alternatives.insert(row.names[0]);
            if (!row.hasFallback && resolutions[i].outcome == tier0::Outcome::Missing) CHECK(families.count(Family(row.names[0])) == 0);
        }
    }
    if (Stubs().empty()) return;
    CHECK(alternatives.count("_Z21ThreadAtomicNotifyOnePKj") == 1);
    CHECK(alternatives.count("_ZN10CUtlBufferC1EiiNS_13BufferFlags_tE") == 1);
    CHECK(alternatives.count("_ZN10CUtlBufferC1EPKviNS_13BufferFlags_tE") == 1);
}

namespace {
// The real libtier0.so of the newest game build, loaded once; null when the archive lacks it.
void* RealTier0()
{
    static void* handle = [] {
        const auto tier0 = generator::FindArchivedModule(generator::DefaultArchiveRoot(), kNewestBuild, "tier0");
        return tier0 && tier0->extension() == ".so" ? dlopen(tier0->c_str(), RTLD_NOW | RTLD_LOCAL) : nullptr;
    }();
    return handle;
}

template <typename F> F Real(const char* name)
{
    auto* function = reinterpret_cast<F>(dlsym(RealTier0(), name));
    REQUIRE(function != nullptr);
    return function;
}

// No assertion and no console warning on parse errors (PARSING_FLAG_SKIP_ASSERT | PARSING_FLAG_SKIP_WARNING).
constexpr unsigned kQuiet = (1u << 1) | (1u << 3);

const std::vector<const char*> kNumbers{ "",
                                         " ",
                                         "0",
                                         "5",
                                         " 5",
                                         "5 ",
                                         "\t7\n",
                                         "5abc",
                                         "+5",
                                         "-5",
                                         "-0",
                                         "0x10",
                                         "0X1f",
                                         "010",
                                         "1e3",
                                         "1.5",
                                         ".5",
                                         "5.",
                                         "+.5e1",
                                         "1,5",
                                         "inf",
                                         "-inf",
                                         "nan",
                                         "true",
                                         "false",
                                         "yes",
                                         "no",
                                         "TRUE",
                                         "Yes",
                                         "on",
                                         "y",
                                         "1",
                                         "2",
                                         "255",
                                         "-1",
                                         "127",
                                         "128",
                                         "-128",
                                         "-129",
                                         "32767",
                                         "32768",
                                         "-32768",
                                         "-32769",
                                         "65535",
                                         "65536",
                                         "2147483647",
                                         "2147483648",
                                         "-2147483648",
                                         "-2147483649",
                                         "4294967295",
                                         "4294967296",
                                         "99999999999",
                                         "9223372036854775807",
                                         "9223372036854775808",
                                         "-9223372036854775808",
                                         "-9223372036854775809",
                                         "18446744073709551615",
                                         "18446744073709551616",
                                         "1e40",
                                         "1e-50",
                                         "3.4e38",
                                         "3.5e38",
                                         "1e308",
                                         "1e309",
                                         "0.1",
                                         "0x1p3",
                                         "  true  ",
                                         "true1",
                                         "abc" };
const std::vector<unsigned> kFlags{ 0, 1u << 5, 1u << 7, 1u << 8, 1u << 9 };

template <typename T> std::string Text(T value)
{
    if constexpr (std::is_floating_point_v<T>) return std::to_string(static_cast<double>(value));
    else
        return std::to_string(static_cast<long long>(value)) + (std::is_unsigned_v<T> ? "u" : "");
}

// One line per input where own code differs from libtier0: value, success and where parsing stopped.
template <typename T, typename Own> void CompareParser(const char* name, Own own, std::vector<std::string>& mismatches)
{
    using Signature = T (*)(const char*, T, bool*, char**, unsigned, void*);
    const auto real = Real<Signature>(name);
    for (const unsigned flags : kFlags)
        for (const char* text : kNumbers)
            for (const bool withRemainder : { false, true })
            {
                bool realOk = false, ownOk = false;
                char *realRest = nullptr, *ownRest = nullptr;
                const T expected = real(text, T(7), &realOk, withRemainder ? &realRest : nullptr, flags | kQuiet, nullptr);
                const T actual = own(text, T(7), &ownOk, withRemainder ? &ownRest : nullptr, flags | kQuiet);
                bool same = expected == actual;
                if constexpr (std::is_floating_point_v<T>) same = same || (std::isnan(expected) && std::isnan(actual));
                const long realStop = withRemainder ? realRest - text : 0, ownStop = withRemainder ? ownRest - text : 0;
                if (same && realOk == ownOk && realStop == ownStop) continue;
                mismatches.push_back(std::string(name) + "(\"" + text + "\") flags " + std::to_string(flags) +
                                     (withRemainder ? " remainder" : "") + ": tier0 " + Text(expected) + (realOk ? " ok" : " failed") +
                                     " stop " + std::to_string(realStop) + ", own " + Text(actual) + (ownOk ? " ok" : " failed") +
                                     " stop " + std::to_string(ownStop));
            }
}

void CheckNone(const std::vector<std::string>& mismatches)
{
    for (std::size_t i = 0; i < mismatches.size() && i < 80; i++)
        MESSAGE(mismatches[i]);
    CHECK(mismatches.size() == 0);
}
} // namespace

TEST_CASE("archive: tier0 own number parsers match libtier0")
{
    if (RealTier0() == nullptr) return;
    using namespace tier0own;
    const auto signed_ = [](auto min, auto max) {
        return [=](const char* buf, decltype(min) def, bool* ok, char** rem, unsigned flags) {
            return static_cast<decltype(min)>(StringToSigned(buf, def, min, max, ok, rem, flags));
        };
    };
    const auto unsigned_ = [](auto max) {
        return [=](const char* buf, decltype(max) def, bool* ok, char** rem, unsigned flags) {
            return static_cast<decltype(max)>(StringToUnsigned(buf, def, max, ok, rem, flags));
        };
    };
    std::vector<std::string> mismatches;
    CompareParser<bool>("V_StringToBool", StringToBool, mismatches);
    CompareParser<std::int16_t>("V_StringToInt16", signed_(std::int16_t(INT16_MIN), std::int16_t(INT16_MAX)), mismatches);
    CompareParser<std::uint16_t>("V_StringToUint16", unsigned_(std::uint16_t(UINT16_MAX)), mismatches);
    CompareParser<std::int32_t>("V_StringToInt32", signed_(std::int32_t(INT32_MIN), std::int32_t(INT32_MAX)), mismatches);
    CompareParser<std::uint32_t>("V_StringToUint32", unsigned_(std::uint32_t(UINT32_MAX)), mismatches);
    CompareParser<std::int64_t>("V_StringToInt64", signed_(std::int64_t(INT64_MIN), std::int64_t(INT64_MAX)), mismatches);
    CompareParser<std::uint64_t>("V_StringToUint64", unsigned_(std::uint64_t(UINT64_MAX)), mismatches);
    CompareParser<float>("V_StringToFloat32", StringToFloat32, mismatches);
    CompareParser<double>("V_StringToFloat64", StringToFloat64, mismatches);
    CheckNone(mismatches);
}

TEST_CASE("archive: tier0 own vector, color and integer parsing match libtier0")
{
    if (RealTier0() == nullptr) return;
    const std::vector<const char*> texts{ "",        "1",        "1 2",       "1 2 3",   "1 2 3 4",     "1 2 3 4 5",
                                          "1,2,3",   "1, 2, 3",  " 1  2  3 ", "1 2 x",   "1.5 -2e1 .5", "255 0 0",
                                          "300 0 0", "-1 0 0 0", "1.5 2 3 4", "(1 2 3)", "1\t2\t3",     "0x10 1 2" };
    using Floats = void (*)(const char*, float*, bool*, char**, unsigned, void*);
    for (const auto& [name, count] : std::vector<std::pair<const char*, int>>{ { "V_StringToVector", 3 },
                                                                               { "V_StringToVector2D", 2 },
                                                                               { "V_StringToVector4D", 4 },
                                                                               { "V_StringToQAngle", 3 },
                                                                               { "V_StringToVectorWS", 3 } })
        for (const char* text : texts)
        {
            const std::string context = std::string(name) + "(\"" + std::string(text) + "\")";
            INFO(context);
            float expected[4] = { 7, 7, 7, 7 }, actual[4] = { 7, 7, 7, 7 };
            bool realOk = false, ownOk = false;
            Real<Floats>(name)(text, expected, &realOk, nullptr, kQuiet, nullptr);
            tier0own::StringToFloats(text, actual, count, &ownOk);
            CHECK(std::memcmp(expected, actual, sizeof(expected)) == 0);
            CHECK(realOk == ownOk);
        }
    using Color = void (*)(const char*, std::uint8_t*, bool*, char**, unsigned, void*);
    for (const char* text : texts)
    {
        const std::string context = "V_StringToColor(\"" + std::string(text) + "\")";
        INFO(context);
        std::uint8_t expected[4] = { 7, 7, 7, 7 }, actual[4] = { 7, 7, 7, 7 };
        bool realOk = false, ownOk = false;
        Real<Color>("V_StringToColor")(text, expected, &realOk, nullptr, kQuiet, nullptr);
        tier0own::StringToColor(text, actual, &ownOk);
        CHECK(std::memcmp(expected, actual, sizeof(expected)) == 0);
        CHECK(realOk == ownOk);
    }
    for (const char* text : kNumbers)
    {
        const std::string context = "V_atoi(\"" + std::string(text) + "\")";
        INFO(context);
        CHECK(Real<std::int64_t (*)(const char*)>("V_atoi")(text) == tier0own::Atoi(text));
    }
}

TEST_CASE("archive: tier0 own float formatting, wildcards and vector growth match libtier0")
{
    if (RealTier0() == nullptr) return;
    for (const double value :
         { 0.0,    -0.0,    1.0,     -1.0,       0.1,      0.5,       1.5,        3.14159265358979, 100.0,       1e6,    9999999.0,
           1e7,    1.5e7,   1e15,    1e16,       1e17,     1e-4,      1e-5,       1.2345e-5,        123456789.0, 3.4e38, 1e300,
           5e-324, 1.0 / 3, 2.0 / 3, 16777217.0, HUGE_VAL, -HUGE_VAL, double(NAN) })
    {
        char expected[64] = {}, actual[64] = {};
        Real<void (*)(float, char*)>("V_FloatToString_Unsafe")(static_cast<float>(value), expected);
        tier0own::FloatToString(static_cast<float>(value), actual);
        CHECK(std::string(expected) == actual);
        Real<void (*)(double, char*)>("V_DoubleToString_Unsafe")(value, expected);
        tier0own::DoubleToString(value, actual);
        CHECK(std::string(expected) == actual);
    }
    const auto wildcards = Real<int (*)(const char*, const char*, bool)>("V_CompareNameWithWildcards");
    for (const auto& [pattern, text] : std::vector<std::pair<const char*, const char*>>{ { "abc", "abc" },
                                                                                         { "abc", "ABC" },
                                                                                         { "a*", "abc" },
                                                                                         { "*c", "abc" },
                                                                                         { "a?c", "abc" },
                                                                                         { "a?c", "ac" },
                                                                                         { "*", "" },
                                                                                         { "", "" },
                                                                                         { "", "a" },
                                                                                         { "a*b*c", "aXbYc" },
                                                                                         { "a*b*c", "aXbY" },
                                                                                         { "**", "x" },
                                                                                         { "abc", "abcd" },
                                                                                         { "abcd", "abc" } })
        for (const bool caseSensitive : { false, true })
        {
            const std::string context =
                std::string(pattern) + " vs " + std::string(text) + std::string(caseSensitive ? " case-sensitive" : "");
            INFO(context);
            CHECK((wildcards(pattern, text, caseSensitive) == 0) ==
                  (tier0own::CompareNameWithWildcards(pattern, text, caseSensitive) == 0));
        }
    const auto growth = Real<int (*)(int, int, int, int)>("UtlVectorMemory_CalcNewAllocationCount");
    for (const int allocated : { 0, 1, 3, 8, 100 })
        for (const int grow : { 0, 1, 4, 10 })
            for (const int size : { 1, 2, 9, 33, 1000 })
                for (const int bytes : { 1, 4, 12, 64, 100 })
                {
                    const std::string context = std::to_string(allocated) + ", " + std::to_string(grow) + ", " + std::to_string(size) +
                                                ", " + std::to_string(bytes);
                    INFO(context);
                    CHECK(growth(allocated, grow, size, bytes) == tier0own::CalcNewAllocationCount(allocated, grow, size, bytes));
                }
}
