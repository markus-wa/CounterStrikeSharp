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
#include <initializer_list>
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

} // namespace counterstrikesharp::tier0own
