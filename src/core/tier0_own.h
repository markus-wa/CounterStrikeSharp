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

#pragma once

// Own code behind the tier0 shim's fallbacks (core/tier0_shim.h) whose behaviour is more than a libc call: parsing and
// formatting the way tier0's V_* functions do, wildcard names and CUtlVector growth. Used only when libtier0.so no
// longer exports the function; tests/native compares them with a real libtier0.so. Pure (no SDK types).
// shortcut: parse errors are not logged (tier0 logs "Error parsing string ..."), and the error listener and the assert
// and warning flags are ignored; log them if a fallback ever carries a release.

#include <cstdint>

namespace counterstrikesharp::tier0own {

// tier0's PARSING_FLAG_* values (tier0_strtools.h) the parsers honour.
constexpr unsigned kParseErrorIfEmpty = 1u << 5;
constexpr unsigned kParseBaseAuto = 1u << 7;
constexpr unsigned kParseBase16 = 1u << 8;
constexpr unsigned kParsePartialResult = 1u << 9;

// V_StringTo{Int,Uint}{16,32,64}: base 10 unless flags say otherwise. min/max bound the value (a 64-bit type saturates
// or wraps like strtoll/strtoull instead). Without remainder the whole string must parse; with it, *remainder is where
// parsing stopped. An empty string parses as 0 unless kParseErrorIfEmpty. Returns defaultValue on failure, except that a
// signed number followed by other text returns what parsed with kParsePartialResult.
std::int64_t StringToSigned(
    const char* buf, std::int64_t defaultValue, std::int64_t min, std::int64_t max, bool* successful, char** remainder, unsigned flags);
std::uint64_t
StringToUnsigned(const char* buf, std::uint64_t defaultValue, std::uint64_t max, bool* successful, char** remainder, unsigned flags);
// "true"/"false"/"yes"/"no" (any case) or an integer, non-zero is true; only true, false, 1 and 0 with kParseErrorIfEmpty.
bool StringToBool(const char* buf, bool defaultValue, bool* successful, char** remainder, unsigned flags);
double StringToFloat64(const char* buf, double defaultValue, bool* successful, char** remainder, unsigned flags);
float StringToFloat32(const char* buf, float defaultValue, bool* successful, char** remainder, unsigned flags);
// count floats separated by whitespace, nothing after the last; out keeps what parsed (the rest zeroed) on failure.
void StringToFloats(const char* buf, float* out, int count, bool* successful);
// 3 or 4 integers in [0, 255] separated by whitespace (alpha 255 when 3); {0, 0, 0, 255} on failure.
void StringToColor(const char* buf, std::uint8_t* rgba, bool* successful);

// Shortest text that reads back as the same value, fixed below 1e7 (float) or 1e16 (double) and above 1e-5, else
// scientific. out holds at least 32 chars.
void FloatToString(float value, char* out);
void DoubleToString(double value, char* out);

// Decimal, or hex with a 0x prefix; stops at the first other character and wraps on overflow.
std::int64_t Atoi(const char* str);

// 0 when compareTo matches pattern ('*' any run, '?' any one character), else non-zero.
int CompareNameWithWildcards(const char* pattern, const char* compareTo, bool caseSensitive);

// A CUtlVector's new capacity for newSize elements: growSize steps; else, from empty, newSize but at least 32 bytes'
// worth, and doubling after that.
int CalcNewAllocationCount(int allocationCount, int growSize, int newSize, int bytesItem);

} // namespace counterstrikesharp::tier0own
