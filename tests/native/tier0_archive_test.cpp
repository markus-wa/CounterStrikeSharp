// The tier0 shim (core/tier0_shim.h) against real libtier0.so files. Local only, skipped when absent:
//  - game builds from the build archive (~/dev/cs2-builds, or $CSSHARP_BUILD_ARCHIVE);
//  - SDK stubs of past tier0 versions: CSSHARP_TIER0_STUBS=<dir of libtier0*.so> ./native_tests -tc="archive: tier0*" -s
#include <doctest.h>

#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>

#include <cmath>
#include <cstdarg>
#include <cstddef>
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

namespace {
// The real tier0's g_pMemAlloc, so that own and real code share one heap.
void** RealMemAlloc() { return *static_cast<void***>(dlsym(RealTier0(), "g_pMemAlloc")); }

template <int slot, typename F> F MemAllocSlot() { return reinterpret_cast<F>((*reinterpret_cast<void***>(RealMemAlloc()))[slot]); }

const tier0own::Allocator kRealAllocator{
    [](std::size_t size) { return MemAllocSlot<2, void* (*)(void*, std::size_t)>()(RealMemAlloc(), size); },
    [](void* memory, std::size_t size) { return MemAllocSlot<3, void* (*)(void*, void*, std::size_t)>()(RealMemAlloc(), memory, size); },
    [](void* memory) { MemAllocSlot<4, void (*)(void*, void*)>()(RealMemAlloc(), memory); },
};

// A CBufferStringN<8 + 56> (or a plain CBufferString, which uses only the first 8 characters).
struct BufferStringN
{
    BufferStringN(bool heapAllowed, std::uint32_t size)
    {
        string.length = 0;
        string.allocated = (heapAllowed ? tier0own::BufferString::kHeapAllowed : 0) | tier0own::BufferString::kInline | size;
        string.heap = nullptr;
    }
    std::string Text() const
    {
        if (string.allocated & tier0own::BufferString::kInline) return reinterpret_cast<const char*>(this) + offsetof(tier0own::BufferString, local);
        return (string.allocated & tier0own::BufferString::kLengthMask) != 0 ? string.heap : "";
    }
    tier0own::BufferString string;
    char storage[56] = {};
};

int OwnFormat(tier0own::BufferString& string, bool append, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = tier0own::BufferStringFormatV(string, append, format, args, kRealAllocator);
    va_end(args);
    return length;
}
} // namespace

TEST_CASE("archive: tier0 own CBufferString behaves as the real one")
{
    if (RealTier0() == nullptr) return;
    using Format = int (*)(void*, const char*, ...);
    const auto format = Real<Format>("_ZN13CBufferString6FormatEPKcz");
    const auto append = Real<Format>("_ZN13CBufferString12AppendFormatEPKcz");
    const auto insert = Real<const char* (*)(void*, int, const char*, int, bool)>("_ZN13CBufferString6InsertEiPKcib");
    const auto purge = Real<void (*)(void*, int)>("_ZN13CBufferString5PurgeEi");

    for (const auto& [heapAllowed, size] : { std::pair{ true, 8u }, { false, 8u }, { true, 64u }, { false, 24u } })
    {
        BufferStringN real(heapAllowed, size), own(heapAllowed, size);
        int step = 0;
        const auto same = [&](int realResult, int ownResult) {
            const std::string context = std::string(heapAllowed ? "heap " : "no heap ") + std::to_string(size) + ", step " + std::to_string(step++);
            INFO(context);
            CHECK(realResult == ownResult);
            CHECK(real.Text() == own.Text());
            CHECK((real.string.length & ~tier0own::BufferString::kLengthMask) == (own.string.length & ~tier0own::BufferString::kLengthMask));
            CHECK((real.string.length & tier0own::BufferString::kLengthMask) == (own.string.length & tier0own::BufferString::kLengthMask));
            CHECK((real.string.allocated & ~tier0own::BufferString::kLengthMask) == (own.string.allocated & ~tier0own::BufferString::kLengthMask));
            CHECK((real.string.allocated & tier0own::BufferString::kLengthMask) == (own.string.allocated & tier0own::BufferString::kLengthMask));
        };
        const auto both = [&](auto&& onReal, auto&& onOwn) { same(onReal(), onOwn()); };
        const auto formatBoth = [&](bool appending, const char* f, auto... args) {
            both([&] { return (appending ? append : format)(&real, f, args...); },
                 [&] { return OwnFormat(own.string, appending, f, args...); });
        };
        const auto insertBoth = [&](int index, const char* text, int count) {
            both([&] { return static_cast<int>(std::strlen(insert(&real, index, text, count, false))); },
                 [&] { return static_cast<int>(std::strlen(tier0own::BufferStringInsert(own.string, index, text, count, kRealAllocator))); });
        };
        formatBoth(false, "%d", 1234567);
        formatBoth(true, " %s=%.1f", "speed", 5.5);
        formatBoth(false, "<%s>", "x");
        insertBoth(0, "[", 1);
        insertBoth(2, "a longer middle part, past any inline storage of 64 characters at all", -1);
        insertBoth(0, nullptr, 5);
        insertBoth(3, "abcdef", 2);
        formatBoth(true, "%s", "");
        // An empty result with room for over 449 chars, or without heap allocation, leaves tier0's length at the capacity
        // minus one (it reserves the room before formatting and does not undo that for nothing formatted). Own code keeps
        // the length right.
        if (heapAllowed) formatBoth(false, "");
        both([&] { purge(&real, static_cast<int>(size) - 8); return 0; }, [&] { tier0own::BufferStringPurge(own.string, static_cast<int>(size) - 8, kRealAllocator); return 0; });
        formatBoth(true, "%08x|%s", 0xbeefu, "after purge");
        both([&] { purge(&real, 0); return 0; }, [&] { tier0own::BufferStringPurge(own.string, 0, kRealAllocator); return 0; });
    }
}

TEST_CASE("archive: tier0 own and real code grow and free each other's CBufferString and CUtlString heap")
{
    if (RealTier0() == nullptr) return;
    const auto insert = Real<const char* (*)(void*, int, const char*, int, bool)>("_ZN13CBufferString6InsertEiPKcib");
    const auto purge = Real<void (*)(void*, int)>("_ZN13CBufferString5PurgeEi");
    const auto setDirect = Real<void (*)(char**, const char*, int)>("_ZN10CUtlString9SetDirectEPKci");
    const auto purgeString = Real<void (*)(char**)>("_ZN10CUtlString5PurgeEv");
    const std::string text = "longer than the inline storage of a plain CBufferString";

    for (const bool realAllocates : { true, false })
    {
        const std::string context = realAllocates ? "real allocates" : "own allocates";
        INFO(context);
        BufferStringN string(true, 8);
        const auto end = [&] { return static_cast<int>(string.string.length & tier0own::BufferString::kLengthMask); };
        const auto ownInsert = [&] { tier0own::BufferStringInsert(string.string, end(), text.c_str(), -1, kRealAllocator); };
        const auto realInsert = [&] { insert(&string, end(), text.c_str(), -1, false); };
        realAllocates ? realInsert() : ownInsert();
        CHECK((string.string.length & tier0own::BufferString::kOwnsHeap) != 0);
        CHECK((string.string.allocated & tier0own::BufferString::kInline) == 0);
        realAllocates ? ownInsert() : realInsert();
        CHECK(string.Text() == text + text);
        realAllocates ? purge(&string, 0) : tier0own::BufferStringPurge(string.string, 0, kRealAllocator);
        CHECK(string.string.length == 0);
        CHECK((string.string.allocated & tier0own::BufferString::kInline) != 0);

        char* utlString = nullptr;
        realAllocates ? setDirect(&utlString, text.c_str(), static_cast<int>(text.size()))
                      : tier0own::UtlStringSetDirect(utlString, text.c_str(), static_cast<int>(text.size()), kRealAllocator);
        realAllocates ? tier0own::UtlStringSetDirect(utlString, "replaced", 8, kRealAllocator) : setDirect(&utlString, "replaced", 8);
        CHECK(std::string(utlString) == "replaced");
        realAllocates ? purgeString(&utlString) : tier0own::UtlStringPurge(utlString, kRealAllocator);
        CHECK(utlString == nullptr);
    }
}

TEST_CASE("archive: tier0 own CUtlBuffer::ParseToken tokenizes as the real one")
{
    if (RealTier0() == nullptr) return;
    const auto construct = Real<void (*)(void*, const void*, int, int)>("_ZN10CUtlBufferC1EPKviNS_13BufferFlags_tE");
    const auto parse = Real<int (*)(void*, const char*, char*, int, bool)>("_ZN10CUtlBuffer10ParseTokenEPK14characterset_tPcib");
    constexpr int kTextReadOnly = 0x1 | 0x8;

    for (const char* breakChars : { "{}()':", "" })
    {
        char breaks[256] = {};
        for (const char* c = breakChars; *c != '\0'; c++)
            breaks[static_cast<unsigned char>(*c)] = 1;
        for (const std::string& command : std::vector<std::string>{ "css_test 1 2 3", "css_test \"a b\" c", "say \"unterminated quote", "  name\"quoted\"tail  ",
                                           "ent_fire a:b(c)", "echo hi // a comment\nnext", "// only a comment", "a//b", "a / b",
                                           "\"\" x", "", "   ", "x", "\t\r\nx\n", "say \"\xc3\xa4\xc3\xb6 \xe2\x82\xac\" \xc3\xa9t\xc3\xa9",
                                           "{\"k\" 'v'}", "abcdefgh \"ijklmn\" opq", "tail\"", std::string("nul\0inside", 10),
                                           std::string("\0lead", 5), std::string("\"a\0b\" c", 7), "a\vb\fc", "\x01x\x7f y", "\"x\"\"y\"" })
            for (const int maxLength : { 512, 5, 1 })
            {
                const std::string context = "\"" + command + "\" breaks \"" + breakChars + "\" max " + std::to_string(maxLength);
                INFO(context);
                alignas(16) unsigned char buffer[0x80] = {};
                construct(buffer, command.data(), static_cast<int>(command.size()), kTextReadOnly);
                auto& realGet = *reinterpret_cast<int*>(buffer + 0x10);
                const auto& realError = *reinterpret_cast<unsigned char*>(buffer + 0x18);
                int get = 0;
                bool overflowed = false;
                for (int i = 0; i < 16 && realError == 0; i++)
                {
                    char realToken[512] = {}, ownToken[512] = {};
                    const int realLength = parse(buffer, breaks, realToken, maxLength, true);
                    const int ownLength =
                        tier0own::ParseToken(command.data(), static_cast<int>(command.size()), get, overflowed, breaks, ownToken, maxLength, true);
                    CHECK(realLength == ownLength);
                    CHECK(std::string(realToken) == std::string(ownToken));
                    CHECK(realGet == get);
                    CHECK((realError != 0) == overflowed);
                    if (realLength < 0) break;
                }
            }
    }
}

TEST_CASE("archive: tier0 own CSplitString::Split splits as the real one")
{
    if (RealTier0() == nullptr) return;
    // CSplitString: CUtlVector<char*> (count, then CUtlMemory: elements, allocated, grow size), its buffer and size.
    struct SplitString
    {
        int count;
        char** elements;
        int allocated;
        int growSize;
        char* buffer;
        int bufferSize;
    };
    const auto split = Real<void (*)(void*, const char*, int, const char**, int, bool)>("_ZN12CSplitString5SplitEPKciPS1_ib");

    for (const std::string& text : std::vector<std::string>{ "60 120 0.05", " 1  2 3 ", "", " ", "a-;b;c-d", "a,b;c", "a,,b", "abc", "x;", ";x", "aAbB" })
        for (std::vector<const char*> separators :
             { std::vector<const char*>{ " " }, { ";", "-;" }, { "-;", ";" }, { ";", "," }, { "b" }, { "B" }, { "", ";" } })
            for (const bool includeEmpty : { false, true })
                for (const int size : { -1, 2 })
                {
                    std::string context = "\"" + text + "\" by";
                    for (const char* separator : separators)
                        context += std::string(" \"") + separator + "\"";
                    context += (includeEmpty ? " with empty" : "") + std::string(", size ") + std::to_string(size);
                    INFO(context);
                    if (size > static_cast<int>(text.size())) continue;
                    SplitString real{};
                    split(&real, text.c_str(), size, separators.data(), static_cast<int>(separators.size()), includeEmpty);
                    std::vector<std::string> realPieces(real.elements, real.elements + real.count);

                    std::string copy = size < 0 ? text : text.substr(0, size);
                    std::vector<std::string> ownPieces;
                    for (const char* piece : tier0own::Split(copy.data(), separators.data(), static_cast<int>(separators.size()), includeEmpty))
                        ownPieces.emplace_back(piece);
                    CHECK(realPieces == ownPieces);
                }
}

TEST_CASE("archive: tier0 own CUtlString members behave as the real ones")
{
    if (RealTier0() == nullptr) return;
    const auto setDirect = Real<void (*)(char**, const char*, int)>("_ZN10CUtlString9SetDirectEPKci");
    const auto trimLeft = Real<void (*)(char**, const char*)>("_ZN10CUtlString8TrimLeftEPKc");
    const auto purge = Real<void (*)(char**)>("_ZN10CUtlString5PurgeEv");
    for (const char* value : { "hello world", " \t\r\nvalue ", "", "x" })
        for (const int length : { -1, 0, 1, 5 })
            for (const char* targets : { "\t\r\n ", "aeluv ", "" })
            {
                const std::string context = std::string("\"") + value + "\" " + std::to_string(length) + " trim \"" + targets + "\"";
                INFO(context);
                const int count = std::min(length, static_cast<int>(std::strlen(value)));
                char* real = nullptr;
                char* own = nullptr;
                setDirect(&real, value, count);
                tier0own::UtlStringSetDirect(own, value, count, kRealAllocator);
                CHECK((real == nullptr) == (own == nullptr));
                if (real != nullptr && own != nullptr) CHECK(std::string(real) == std::string(own));
                setDirect(&real, real, count);
                tier0own::UtlStringSetDirect(own, own, count, kRealAllocator);
                trimLeft(&real, targets);
                tier0own::UtlStringTrimLeft(own, targets, kRealAllocator);
                CHECK((real == nullptr) == (own == nullptr));
                if (real != nullptr && own != nullptr) CHECK(std::string(real) == std::string(own));
                purge(&real);
                tier0own::UtlStringPurge(own, kRealAllocator);
                CHECK(real == nullptr);
            }
}
