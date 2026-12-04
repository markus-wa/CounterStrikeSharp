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

#include "core/tier0_own.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>

namespace counterstrikesharp::tier0own {

namespace {
int Base(unsigned flags) { return (flags & kParseBaseAuto) ? 0 : (flags & kParseBase16) ? 16 : 10; }

// Shared by every number parser: the empty string, and text after the number. parse returns false when it parsed nothing
// or the value is out of range. With partial, a number followed by other text returns what parsed (still unsuccessful).
template <typename T, typename Parse>
T ParseNumber(const char* buf, T defaultValue, bool* successful, char** remainder, unsigned flags, bool partial, Parse parse)
{
    if (buf == nullptr) buf = "";
    char* end = const_cast<char*>(buf);
    T value{};
    const bool parsed = *buf == '\0' ? (flags & kParseErrorIfEmpty) == 0 : parse(buf, &end, value);
    const bool ok = parsed && (remainder != nullptr || *end == '\0');
    if (remainder != nullptr) *remainder = end;
    if (successful != nullptr) *successful = ok;
    return ok || (parsed && partial) ? value : defaultValue;
}

// tier0 reads no hex floats: "0x10" parses as 0, stopping at 'x'. On failure, end is past the leading whitespace.
template <typename T, typename Strto> bool ParseFloat(const char* buf, char** end, T& value, Strto strto)
{
    const char* start = buf;
    while (std::isspace(static_cast<unsigned char>(*start)))
        start++;
    const char* p = start + (*start == '+' || *start == '-');
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
    {
        value = *start == '-' ? -T(0) : T(0);
        *end = const_cast<char*>(p + 1);
        return true;
    }
    value = strto(start, end);
    return *end != start;
}

template <typename T> void FormatShortest(T value, int maxDigits, int fixedBelowExponent, char* out)
{
    if (!std::isfinite(value))
    {
        std::strcpy(out, std::isnan(value) ? "nan" : value < 0 ? "-inf" : "inf");
        return;
    }
    char text[64];
    int digits = 1;
    for (; digits < maxDigits; digits++)
    {
        std::snprintf(text, sizeof(text), "%.*e", digits - 1, static_cast<double>(value));
        if (static_cast<T>(std::strtod(text, nullptr)) == value) break;
    }
    std::snprintf(text, sizeof(text), "%.*e", digits - 1, static_cast<double>(value));
    const int exponent = std::atoi(std::strchr(text, 'e') + 1);
    if (exponent < -4 || exponent >= fixedBelowExponent) std::strcpy(out, text);
    else
        std::snprintf(out, 32, "%.*f", digits - 1 - exponent > 0 ? digits - 1 - exponent : 0, static_cast<double>(value));
}

bool Matches(const char* pattern, const char* text, bool caseSensitive)
{
    const auto same = [caseSensitive](char a, char b) {
        return caseSensitive ? a == b : std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    const char* star = nullptr;
    const char* resume = nullptr;
    while (*text)
    {
        if (*pattern == '*')
        {
            star = pattern++;
            resume = text;
        }
        else if (*pattern == '?' || (*pattern && same(*pattern, *text)))
        {
            pattern++;
            text++;
        }
        else if (star)
        {
            pattern = star + 1;
            text = ++resume;
        }
        else
            return false;
    }
    while (*pattern == '*')
        pattern++;
    return *pattern == '\0';
}
} // namespace

std::int64_t StringToSigned(
    const char* buf, std::int64_t defaultValue, std::int64_t min, std::int64_t max, bool* successful, char** remainder, unsigned flags)
{
    return ParseNumber<std::int64_t>(buf, defaultValue, successful, remainder, flags, (flags & kParsePartialResult) != 0,
                                     [&](const char* text, char** end, std::int64_t& value) {
        value = std::strtoll(text, end, Base(flags));
        return *end != text && value >= min && value <= max;
    });
}

std::uint64_t
StringToUnsigned(const char* buf, std::uint64_t defaultValue, std::uint64_t max, bool* successful, char** remainder, unsigned flags)
{
    return ParseNumber<std::uint64_t>(buf, defaultValue, successful, remainder, flags, false,
                                      [&](const char* text, char** end, std::uint64_t& value) {
        value = std::strtoull(text, end, Base(flags));
        return *end != text && value <= max;
    });
}

bool StringToBool(const char* buf, bool defaultValue, bool* successful, char** remainder, unsigned flags)
{
    return ParseNumber<bool>(buf, defaultValue, successful, remainder, flags, false, [flags](const char* text, char** end, bool& value) {
        // tier0 takes only true, false, 1 and 0 when an empty string is an error.
        const bool strict = (flags & kParseErrorIfEmpty) != 0;
        for (const auto& [word, meaning] :
             { std::pair{ "true", true }, { "false", false }, { "1", true }, { "0", false }, { "yes", true }, { "no", false } })
        {
            const std::size_t length = std::strlen(word);
            if (strict && (std::strcmp(word, "yes") == 0 || std::strcmp(word, "no") == 0)) continue;
            if (std::strlen(text) == length && CompareNameWithWildcards(word, text, false) == 0)
            {
                value = meaning;
                *end = const_cast<char*>(text + length);
                return true;
            }
        }
        if (strict) return false;
        value = std::strtoll(text, end, Base(flags)) != 0;
        return *end != text;
    });
}

double StringToFloat64(const char* buf, double defaultValue, bool* successful, char** remainder, unsigned flags)
{
    return ParseNumber<double>(buf, defaultValue, successful, remainder, flags, false, [](const char* text, char** end, double& value) {
        return ParseFloat(text, end, value, [](const char* s, char** e) {
            return std::strtod(s, e);
        });
    });
}

float StringToFloat32(const char* buf, float defaultValue, bool* successful, char** remainder, unsigned flags)
{
    return ParseNumber<float>(buf, defaultValue, successful, remainder, flags, false, [](const char* text, char** end, float& value) {
        return ParseFloat(text, end, value, [](const char* s, char** e) {
            return std::strtof(s, e);
        });
    });
}

void StringToFloats(const char* buf, float* out, int count, bool* successful)
{
    for (int i = 0; i < count; i++)
        out[i] = 0;
    const char* p = buf != nullptr ? buf : "";
    bool ok = true;
    for (int i = 0; i < count && ok; i++)
    {
        char* end = nullptr;
        ok = ParseFloat(p, &end, out[i], [](const char* s, char** e) {
            return std::strtof(s, e);
        });
        if (!ok) out[i] = 0;
        p = end;
    }
    if (successful != nullptr) *successful = ok && *p == '\0';
}

void StringToColor(const char* buf, std::uint8_t* rgba, bool* successful)
{
    const char* p = buf != nullptr ? buf : "";
    long parts[4] = { 0, 0, 0, 255 };
    int count = 0;
    bool ok = true;
    while (count < 4 && *p != '\0' && ok)
    {
        char* end = nullptr;
        parts[count] = std::strtol(p, &end, 10);
        ok = end != p && parts[count] >= 0 && parts[count] <= 255;
        count++;
        p = end;
    }
    ok = ok && count >= 3 && *p == '\0';
    for (int i = 0; i < 4; i++)
        rgba[i] = ok ? static_cast<std::uint8_t>(parts[i]) : (i == 3 ? 255 : 0);
    if (successful != nullptr) *successful = ok;
}

void FloatToString(float value, char* out) { FormatShortest(value, 9, 7, out); }

void DoubleToString(double value, char* out) { FormatShortest(value, 17, 16, out); }

std::int64_t Atoi(const char* str)
{
    const char* p = str;
    while (std::isspace(static_cast<unsigned char>(*p)))
        p++;
    const bool negative = *p == '-';
    if (*p == '+' || *p == '-') p++;
    const bool hex = p[0] == '0' && (p[1] == 'x' || p[1] == 'X');
    if (hex) p += 2;
    std::uint64_t value = 0;
    for (;; p++)
    {
        const int digit = std::isdigit(static_cast<unsigned char>(*p))           ? *p - '0'
                          : hex && std::isxdigit(static_cast<unsigned char>(*p)) ? std::tolower(static_cast<unsigned char>(*p)) - 'a' + 10
                                                                                 : -1;
        if (digit < 0) break;
        value = value * (hex ? 16 : 10) + static_cast<std::uint64_t>(digit);
    }
    return static_cast<std::int64_t>(negative ? 0 - value : value);
}

int CompareNameWithWildcards(const char* pattern, const char* compareTo, bool caseSensitive)
{
    return Matches(pattern, compareTo, caseSensitive) ? 0 : 1;
}

int CalcNewAllocationCount(int allocationCount, int growSize, int newSize, int bytesItem)
{
    if (growSize > 0) return (newSize + growSize - 1) / growSize * growSize;
    const int initial = (32 + bytesItem - 1) / bytesItem;
    if (allocationCount <= 0) return newSize > initial ? newSize : initial;
    long long count = allocationCount;
    while (count < newSize)
        count *= 2;
    return count > 0x7fffffff ? newSize : static_cast<int>(count);
}

void UtlStringPurge(char*& string, const Allocator& allocator)
{
    if (string != nullptr) allocator.free(string);
    string = nullptr;
}

void UtlStringSetDirect(char*& string, const char* value, int length, const Allocator& allocator)
{
    if (value == nullptr || length <= 0) return UtlStringPurge(string, allocator);
    if (value == string) return;
    char* old = string;
    string = static_cast<char*>(allocator.alloc(length + 1));
    std::memcpy(string, value, length);
    string[length] = '\0';
    if (old != nullptr) allocator.free(old);
}

void UtlStringTrimLeft(char*& string, const char* targets, const Allocator& allocator)
{
    if (string == nullptr) return;
    const std::size_t trimmed = std::strspn(string, targets);
    if (trimmed == 0) return;
    const std::size_t rest = std::strlen(string + trimmed);
    if (rest == 0) return UtlStringPurge(string, allocator);
    std::memmove(string, string + trimmed, rest + 1);
}

namespace {
using BS = BufferString;

int Length(const BS& string) { return static_cast<int>(string.length & BS::kLengthMask); }
int Capacity(const BS& string) { return static_cast<int>(string.allocated & BS::kLengthMask); }

// The characters: inline past the two counts (raw, as a CBufferStringN's storage continues after local), or the heap.
char* Base(BS& string)
{
    if (string.allocated & BS::kInline) return reinterpret_cast<char*>(&string) + offsetof(BS, local);
    return Capacity(string) != 0 ? string.heap : nullptr;
}

// tier0's CBufferString::GetAllocChars: the heap capacity for length chars, rounded up to a chunk that grows with the
// length; past 2047 chars the capacity doubles until it fits, plus 512.
int AllocChars(int capacity, int length)
{
    for (const auto& [limit, chunk] : { std::pair{ 0xff, 16 }, { 0x1ff, 32 }, { 0x2ff, 64 }, { 0x3ff, 128 }, { 0x7ff, 256 } })
        if (length <= limit) return (length + (capacity >= 9 ? chunk / 2 - 1 : 1) + chunk - 1) & ~(chunk - 1);
    long long grown = std::max(capacity, 1);
    while (length > grown)
    {
        if (grown > 0x1ffffffe) return BS::kLengthMask;
        grown *= 2;
    }
    return BS::kLengthMask - grown > 512 ? static_cast<int>(grown + 512) : static_cast<int>(BS::kLengthMask);
}

// Makes room for length chars and the terminator on the heap when it does not fit and heap allocation is allowed;
// keeps the capacity otherwise. The capacity is what was asked of the allocator, where tier0 takes the block's usable
// size when larger: only how soon it reallocates differs.
char* Reserve(BS& string, int length, const Allocator& allocator)
{
    const int capacity = Capacity(string);
    if (length < capacity || (string.allocated & BS::kHeapAllowed) == 0) return Base(string);
    const int grown = AllocChars(capacity, length);
    char* heap;
    if (string.length & BS::kOwnsHeap) heap = static_cast<char*>(allocator.realloc(string.heap, grown));
    else
    {
        heap = static_cast<char*>(allocator.alloc(grown));
        // Inline or someone else's: copy what is there (local overlaps heap, so before setting it).
        const char* old = Base(string);
        if (old != nullptr) std::memcpy(heap, old, Length(string) + 1);
        else
            heap[0] = '\0';
    }
    string.heap = heap;
    string.length |= BS::kOwnsHeap;
    string.allocated = (string.allocated & BS::kHeapAllowed) | static_cast<std::uint32_t>(grown);
    return heap;
}
} // namespace

const char* BufferStringInsert(BS& string, int index, const char* text, int count, const Allocator& allocator)
{
    if (text == nullptr) count = 0;
    else if (count < 0)
        count = static_cast<int>(std::strlen(text));
    const int length = Length(string);
    char* base = Reserve(string, length + count, allocator);
    if (base == nullptr)
    {
        if (count > 0) string.length |= BS::kOverflowed;
        return "";
    }
    const int newLength = std::min(length + count, Capacity(string) - 1);
    if (newLength < length + count) string.length |= BS::kOverflowed;
    if (index + count < newLength) std::memmove(base + index + count, base + index, newLength - index - count);
    if (newLength > index) std::memcpy(base + index, text, std::min(count, newLength - index));
    base[newLength] = '\0';
    string.length = (string.length & ~BS::kLengthMask) | static_cast<std::uint32_t>(newLength);
    return base;
}

int BufferStringFormatV(BS& string, bool append, const char* format, va_list args, const Allocator& allocator)
{
    // Cleared first, as tier0 does (an argument pointing into the string reads it empty), then formatted aside, so that
    // growth cannot move what an argument points to.
    if (!append)
    {
        if (char* base = Base(string)) base[0] = '\0';
        string.length &= ~BS::kLengthMask;
    }
    va_list measure;
    va_copy(measure, args);
    const int count = std::vsnprintf(nullptr, 0, format, measure);
    va_end(measure);
    std::string text(count > 0 ? count : 0, '\0');
    if (count > 0) std::vsnprintf(text.data(), text.size() + 1, format, args);
    if (count < 0)
    {
        string.length |= BS::kOverflowed;
        return 0;
    }
    BufferStringInsert(string, Length(string), text.data(), count, allocator);
    return Length(string);
}

void BufferStringPurge(BS& string, int preserveBytes, const Allocator& allocator)
{
    std::uint32_t capacity = static_cast<std::uint32_t>(preserveBytes) + sizeof(string.local);
    if (string.allocated & BS::kInline) capacity = std::max(capacity, string.allocated & BS::kLengthMask);
    if ((string.length & BS::kOwnsHeap) && string.heap != nullptr) allocator.free(string.heap);
    string.heap = nullptr;
    string.length = 0;
    string.allocated = (string.allocated & BS::kHeapAllowed) | BS::kInline | (capacity & BS::kLengthMask);
}

int ParseToken(const char* data, int end, int& get, bool& overflowed, const char* breaks, char* token, int maxLength, bool parseComments)
{
    // tier0's GetChar: the next char, or 0 and overflowed past the end.
    const auto next = [&]() -> char {
        if (overflowed || get >= end)
        {
            overflowed = true;
            return '\0';
        }
        return data[get++];
    };
    const auto isBreak = [&](char c) {
        return breaks[static_cast<unsigned char>(c)] != 0;
    };

    token[0] = '\0';
    for (;;)
    {
        if (overflowed) return -1;
        // tier0's EatWhiteSpace: '\t' to '\r' and space, whatever the locale.
        while (get < end && (data[get] == ' ' || (data[get] >= '\t' && data[get] <= '\r')))
            get++;
        if (get >= end) overflowed = true;
        if (!parseComments || overflowed || get + 2 > end || data[get] != '/' || data[get + 1] != '/') break;
        get += 2;
        for (char c = next(); !overflowed && c != '\n'; c = next())
        {
        }
    }

    char c = next();
    if (c == '\0') return -1;

    int length = 0;
    if (c == '"')
    {
        while (!overflowed)
        {
            c = next();
            if (c == '"' || c == '\0') break;
            token[length] = c;
            if (++length == maxLength)
            {
                token[length - 1] = '\0';
                return maxLength;
            }
        }
        token[length] = '\0';
        return length;
    }

    if (isBreak(c))
    {
        token[0] = maxLength > 1 ? c : '\0';
        token[maxLength > 1 ? 1 : 0] = '\0';
        return 1;
    }

    for (;;)
    {
        token[length] = c;
        if (++length == maxLength)
        {
            token[length - 1] = '\0';
            return maxLength;
        }
        c = next();
        if (overflowed) break;
        // Control characters and space end a word, NUL and bytes past 0x7f do not.
        const auto byte = static_cast<unsigned char>(c);
        if (isBreak(c) || c == '"' || (byte >= 1 && byte <= ' ') || byte == 0x7f)
        {
            get--;
            break;
        }
    }
    token[length] = '\0';
    return length;
}

namespace {
// tier0's V_stristr_fast: the first occurrence of an ASCII-caseless match.
char* FindCaseless(char* text, const char* pattern)
{
    const auto lower = [](char c) {
        return std::tolower(static_cast<unsigned char>(c));
    };
    for (; *text != '\0'; text++)
    {
        std::size_t i = 0;
        while (pattern[i] != '\0' && lower(text[i]) == lower(pattern[i]))
            i++;
        if (pattern[i] == '\0') return text;
    }
    return nullptr;
}
} // namespace

std::vector<char*> Split(char* text, const char* const* separators, int count, bool includeEmpty)
{
    std::vector<char*> pieces;
    for (char* current = text;;)
    {
        char* first = nullptr;
        std::size_t firstLength = 0;
        for (int i = 0; i < count; i++)
        {
            if (separators[i][0] == '\0') continue;
            char* found = FindCaseless(current, separators[i]);
            if (found != nullptr && (first == nullptr || found < first))
            {
                first = found;
                firstLength = std::strlen(separators[i]);
            }
        }
        if (first != nullptr) *first = '\0';
        if (includeEmpty || *current != '\0') pieces.push_back(current);
        if (first == nullptr) return pieces;
        current = first + firstLength;
    }
}

} // namespace counterstrikesharp::tier0own
