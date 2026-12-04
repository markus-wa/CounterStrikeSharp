// The own members of CUtlString, CBufferString, CUtlBuffer and CSplitString (core/tier0_own.h), as their callers use
// them: KV3 and ConVar text in CBufferStrings, ConVar strings in CUtlStrings, CCommand::Tokenize, KV3 arrays read
// from a string. tier0_archive_test.cpp compares them with a real libtier0.so.
#include <doctest.h>

#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "core/tier0_own.h"

using namespace counterstrikesharp::tier0own;

namespace {
// malloc, remembering what is live, so that a test sees every block freed exactly once.
std::set<void*> live;
const Allocator kTracked{
    [](std::size_t size) {
        void* memory = std::malloc(size);
        live.insert(memory);
        return memory;
    },
    [](void* memory, std::size_t size) {
        REQUIRE(live.erase(memory) == 1);
        void* grown = std::realloc(memory, size);
        live.insert(grown);
        return grown;
    },
    [](void* memory) {
        REQUIRE(live.erase(memory) == 1);
        std::free(memory);
    },
};

constexpr std::uint32_t kLengthMask = BufferString::kLengthMask;

// CBufferString(bAllowHeapAllocation), or CBufferStringN<8 + extra> with extra > 0.
template <std::size_t extra = 0> struct Buffer
{
    explicit Buffer(bool heapAllowed = true)
    {
        string.length = 0;
        string.allocated = (heapAllowed ? BufferString::kHeapAllowed : 0) | BufferString::kInline | (8 + extra);
        string.heap = nullptr;
    }
    ~Buffer() { BufferStringPurge(string, extra, kTracked); }

    const char* Get() const
    {
        if (string.allocated & BufferString::kInline) return string.local;
        return (string.allocated & kLengthMask) != 0 ? string.heap : "";
    }
    int Length() const { return static_cast<int>(string.length & kLengthMask); }
    bool OnHeap() const { return (string.allocated & BufferString::kInline) == 0; }
    bool Overflowed() const { return (string.length & BufferString::kOverflowed) != 0; }

    int Format(bool append, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        const int length = BufferStringFormatV(string, append, format, args, kTracked);
        va_end(args);
        return length;
    }

    BufferString string;
    char storage[extra > 0 ? extra : 1];
};

std::vector<std::string> Tokenize(const std::string& command, const char* breakChars = "{}()':", int maxLength = 512)
{
    char breaks[256] = {};
    for (const char* c = breakChars; *c != '\0'; c++)
        breaks[static_cast<unsigned char>(*c)] = 1;
    std::vector<std::string> tokens;
    std::vector<char> token(maxLength);
    int get = 0;
    bool overflowed = false;
    for (;;)
    {
        const int length = ParseToken(command.data(), static_cast<int>(command.size()), get, overflowed, breaks, token.data(), maxLength, true);
        if (length < 0) break;
        tokens.emplace_back(token.data());
        if (overflowed) break;
    }
    return tokens;
}

std::vector<std::string> SplitOf(std::string text, std::vector<const char*> separators, bool includeEmpty = false)
{
    std::vector<std::string> pieces;
    for (const char* piece : Split(text.data(), separators.data(), static_cast<int>(separators.size()), includeEmpty))
        pieces.emplace_back(piece);
    return pieces;
}
} // namespace

TEST_CASE("tier0 own CBufferString: formats inline, grows onto the heap, and frees what it allocated")
{
    {
        Buffer<> buffer;
        CHECK(buffer.Format(false, "%d", 1234567) == 7);
        CHECK(std::string(buffer.Get()) == "1234567");
        CHECK_FALSE(buffer.OnHeap());

        CHECK(buffer.Format(true, " %s=%.1f", "speed", 5.5) == 17);
        CHECK(std::string(buffer.Get()) == "1234567 speed=5.5");
        CHECK(buffer.OnHeap());
        CHECK(buffer.Length() == 17);
        CHECK((buffer.string.allocated & kLengthMask) >= 18);
        CHECK((buffer.string.length & BufferString::kOwnsHeap) != 0);

        CHECK(buffer.Format(false, "<%s>", "x") == 3);
        CHECK(std::string(buffer.Get()) == "<x>");
        CHECK(live.size() == 1);
    }
    CHECK(live.empty());
}

TEST_CASE("tier0 own CBufferString: inserts at any index, counts strlen for -1 and nothing for null")
{
    Buffer<> buffer;
    BufferStringInsert(buffer.string, 0, "13", -1, kTracked);
    BufferStringInsert(buffer.string, 1, "2", -1, kTracked);
    BufferStringInsert(buffer.string, 3, "45678", 3, kTracked);
    CHECK(std::string(buffer.Get()) == "123456");
    CHECK(std::string(BufferStringInsert(buffer.string, 0, nullptr, 5, kTracked)) == "123456");
    CHECK(std::string(BufferStringInsert(buffer.string, 6, " and a tail longer than eight", -1, kTracked)) == "123456 and a tail longer than eight");
    CHECK(std::string(BufferStringInsert(buffer.string, 0, "[", 1, kTracked)) == "[123456 and a tail longer than eight");
    CHECK(buffer.Length() == 36);
}

TEST_CASE("tier0 own CBufferString: Format clears before formatting, AppendFormat keeps an argument pointing into it")
{
    Buffer<> buffer;
    buffer.Format(false, "%s", "a string longer than eight");
    buffer.Format(true, "|%s", buffer.Get());
    CHECK(std::string(buffer.Get()) == "a string longer than eight|a string longer than eight");
    buffer.Format(false, "<%s>", buffer.Get());
    CHECK(std::string(buffer.Get()) == "<>");
}

TEST_CASE("tier0 own CBufferString: grows in chunks the way tier0 sizes them")
{
    Buffer<> buffer;
    buffer.Format(false, "%s", std::string(17, 'x').c_str());
    CHECK((buffer.string.allocated & kLengthMask) == 32);
    buffer.Format(true, "%s", std::string(56, 'x').c_str());
    CHECK((buffer.string.allocated & kLengthMask) == 80);
    buffer.Format(true, "%s", std::string(300, 'x').c_str());
    CHECK((buffer.string.allocated & kLengthMask) == 416);
    buffer.Format(true, "%s", std::string(2000, 'x').c_str());
    CHECK((buffer.string.allocated & kLengthMask) == 3840);
    CHECK(buffer.Length() == 2373);
}

TEST_CASE("tier0 own CBufferString: a CBufferStringN stays inline up to its size, then moves to the heap")
{
    Buffer<56> buffer;
    buffer.Format(false, "%s", std::string(63, 'x').c_str());
    CHECK_FALSE(buffer.OnHeap());
    CHECK(live.empty());
    buffer.Format(true, "y");
    CHECK(buffer.OnHeap());
    CHECK(std::string(buffer.Get()) == std::string(63, 'x') + "y");

    // PurgeN: back to its own inline storage.
    BufferStringPurge(buffer.string, 56, kTracked);
    CHECK(live.empty());
    CHECK_FALSE(buffer.OnHeap());
    CHECK((buffer.string.allocated & kLengthMask) == 64);
    CHECK((buffer.string.allocated & BufferString::kHeapAllowed) != 0);
    CHECK(std::string(buffer.Get()).empty());
}

TEST_CASE("tier0 own CBufferString: without heap allocation it truncates and marks the overflow")
{
    Buffer<8> buffer(false);
    CHECK(buffer.Format(false, "%s", "0123456789abcdefXYZ") == 15);
    CHECK(std::string(buffer.Get()) == "0123456789abcde");
    CHECK(buffer.Overflowed());
    CHECK_FALSE(buffer.OnHeap());
    BufferStringInsert(buffer.string, 0, "<", 1, kTracked);
    CHECK(std::string(buffer.Get()) == "<0123456789abcd");
    CHECK(live.empty());
}

TEST_CASE("tier0 own CBufferString: a heap buffer it does not own is copied on growth and never freed")
{
    char external[16] = "outside";
    Buffer<> buffer;
    buffer.string.heap = external;
    buffer.string.length = 7;
    buffer.string.allocated = BufferString::kHeapAllowed | sizeof(external);
    buffer.Format(true, " and more than sixteen");
    CHECK(std::string(buffer.Get()) == "outside and more than sixteen");
    CHECK(std::string(external) == "outside");
    CHECK(live.size() == 1);
}

TEST_CASE("tier0 own CUtlString: sets copies, purges, keeps an aliased value and trims the left")
{
    char* string = nullptr;
    UtlStringSetDirect(string, "hello world", 5, kTracked);
    REQUIRE(string != nullptr);
    CHECK(std::string(string) == "hello");
    UtlStringSetDirect(string, string, 5, kTracked);
    CHECK(std::string(string) == "hello");
    CHECK(live.size() == 1);

    UtlStringSetDirect(string, " \t\r\nvalue ", 10, kTracked);
    UtlStringTrimLeft(string, "\t\r\n ", kTracked);
    CHECK(std::string(string) == "value ");
    UtlStringTrimLeft(string, "aeluv ", kTracked);
    CHECK(string == nullptr);

    UtlStringSetDirect(string, "x", 0, kTracked);
    CHECK(string == nullptr);
    UtlStringSetDirect(string, "y", 1, kTracked);
    UtlStringPurge(string, kTracked);
    CHECK(string == nullptr);
    CHECK(live.empty());
}

TEST_CASE("tier0 own CUtlBuffer::ParseToken: tokenizes a command like CCommand::Tokenize")
{
    CHECK(Tokenize("css_test 1 2 3") == std::vector<std::string>{ "css_test", "1", "2", "3" });
    CHECK(Tokenize("css_test \"a b\" c") == std::vector<std::string>{ "css_test", "a b", "c" });
    CHECK(Tokenize("say \"unterminated quote") == std::vector<std::string>{ "say", "unterminated quote" });
    CHECK(Tokenize("  name\"quoted\"tail  ") == std::vector<std::string>{ "name", "quoted", "tail" });
    CHECK(Tokenize("ent_fire a:b(c)") == std::vector<std::string>{ "ent_fire", "a", ":", "b", "(", "c", ")" });
    CHECK(Tokenize("say \xc3\xa9t\xc3\xa9 \xe2\x82\xac") == std::vector<std::string>{ "say", "\xc3\xa9t\xc3\xa9", "\xe2\x82\xac" });
    CHECK(Tokenize("\x01x\x7fy\tz") == std::vector<std::string>{ "\x01x", "\x7fy", "z" });
    CHECK(Tokenize("echo hi // a comment\nnext") == std::vector<std::string>{ "echo", "hi", "next" });
    CHECK(Tokenize("\"\" x") == std::vector<std::string>{ "", "x" });
    CHECK(Tokenize("").empty());
    CHECK(Tokenize("   ").empty());
}

TEST_CASE("tier0 own CUtlBuffer::ParseToken: a token that does not fit returns maxLength, truncated")
{
    char breaks[256] = {};
    char token[5];
    int get = 0;
    bool overflowed = false;
    const std::string text = "abcdefgh \"ijklmn\"";
    CHECK(ParseToken(text.data(), static_cast<int>(text.size()), get, overflowed, breaks, token, 5, true) == 5);
    CHECK(std::string(token) == "abcd");
    CHECK(get == 5);
    get = 9;
    CHECK(ParseToken(text.data(), static_cast<int>(text.size()), get, overflowed, breaks, token, 5, true) == 5);
    CHECK(std::string(token) == "ijkl");
    CHECK_FALSE(overflowed);
}

TEST_CASE("tier0 own CUtlBuffer::ParseToken: reading past the end returns -1 and sets the overflow")
{
    char breaks[256] = {};
    char token[16];
    int get = 0;
    bool overflowed = false;
    const std::string text = "last";
    CHECK(ParseToken(text.data(), 4, get, overflowed, breaks, token, 16, true) == 4);
    CHECK(overflowed);
    CHECK(ParseToken(text.data(), 4, get, overflowed, breaks, token, 16, true) == -1);
    CHECK(std::string(token).empty());
}

TEST_CASE("tier0 own CSplitString::Split: splits a KV3 array string, skipping empty pieces unless asked")
{
    CHECK(SplitOf("60 120 0.05", { " " }) == std::vector<std::string>{ "60", "120", "0.05" });
    CHECK(SplitOf(" 1  2 3 ", { " " }) == std::vector<std::string>{ "1", "2", "3" });
    CHECK(SplitOf(" 1  2 3 ", { " " }, true) == std::vector<std::string>{ "", "1", "", "2", "3", "" });
    CHECK(SplitOf("", { " " }).empty());
    CHECK(SplitOf("a-;b;c-d", { ";", "-;" }) == std::vector<std::string>{ "a", "b", "c-d" });
    CHECK(SplitOf("a,b;c", { ";", "," }) == std::vector<std::string>{ "a", "b", "c" });
    CHECK(SplitOf("1x2X3", { "x" }) == std::vector<std::string>{ "1", "2", "3" });
}
