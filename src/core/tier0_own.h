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

// Own code for tier0 (core/tier0_shim.h) whose behaviour is more than a libc call. Pure (no SDK types): tests/native
// compares it with a real libtier0.so, and core/tier0_linux.cpp binds it to the SDK's declarations.
//  - The fallbacks of the shim's table: parsing and formatting the way tier0's V_* functions do, wildcard names and
//    CUtlVector growth. Used only when libtier0.so no longer exports the function.
//    shortcut: parse errors are not logged (tier0 logs "Error parsing string ..."), and the error listener and the
//    assert and warning flags are ignored; log them if a fallback ever carries a release.
//  - The members of CUtlString, CBufferString, CUtlBuffer and CSplitString the core uses, always own code. Their memory
//    crosses the engine boundary (ConVar values and callbacks), so they allocate only through tier0's g_pMemAlloc.

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <vector>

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

// tier0's allocator (g_pMemAlloc's Alloc, Realloc and Free): the engine frees what the members below allocate and the
// other way round.
struct Allocator
{
    void* (*alloc)(std::size_t size);
    void* (*realloc)(void* memory, std::size_t size);
    void (*free)(void* memory);
};

// CUtlString is one heap pointer, null when empty.
// SetDirect: the first length chars of value; null value or length <= 0 purges; value being the string keeps it.
void UtlStringSetDirect(char*& string, const char* value, int length, const Allocator& allocator);
void UtlStringPurge(char*& string, const Allocator& allocator);
// Drops the leading characters that are in targets; purges when none are left.
void UtlStringTrimLeft(char*& string, const char* targets, const Allocator& allocator);

// CBufferString's layout (tier0/buffer_string.h). The top two bits of length and allocated are flags. The characters
// are inline (the 8 bytes here, plus what a CBufferStringN adds after them) or on the heap.
struct BufferString
{
    static constexpr std::uint32_t kLengthMask = (1u << 30) - 1;
    static constexpr std::uint32_t kOverflowed = 1u << 30; // length: a write did not fit and heap allocation is off
    static constexpr std::uint32_t kOwnsHeap = 1u << 31; // length: heap is ours to free
    static constexpr std::uint32_t kInline = 1u << 30; // allocated
    static constexpr std::uint32_t kHeapAllowed = 1u << 31; // allocated

    std::uint32_t length;
    std::uint32_t allocated;
    union
    {
        char* heap;
        char local[8];
    };
};

// Inserts count chars of text (strlen when negative, none when null) at index (<= the length). Grows on the heap when
// allowed, else truncates and sets kOverflowed. Returns the string.
const char* BufferStringInsert(BufferString& string, int index, const char* text, int count, const Allocator& allocator);
// printf into the string, replacing it (cleared first) or appended. Returns the new length, 0 when the format fails (kOverflowed set).
int BufferStringFormatV(BufferString& string, bool append, const char* format, va_list args, const Allocator& allocator);
// Frees an owned heap buffer and empties the string to inline storage of preserveBytes + 8 (at least what it had inline).
void BufferStringPurge(BufferString& string, int preserveBytes, const Allocator& allocator);

// CUtlBuffer::ParseToken on a text buffer's bytes [0, end), reading from get: skips whitespace (and // comments with
// parseComments), then reads a quoted string, one char of breaks (256 flags), or a word up to whitespace, a quote or a
// break. Returns its length, maxLength when it did not fit (token truncated), or -1 at the end. Reading past end sets
// overflowed, as tier0 sets the buffer's get-overflow error.
int ParseToken(const char* data, int end, int& get, bool& overflowed, const char* breaks, char* token, int maxLength, bool parseComments);

// CSplitString::Split: cuts text in place at each separator (ASCII case ignored; the earliest match wins, the first
// separator on a tie),
// returning the pieces; empty pieces only with includeEmpty.
std::vector<char*> Split(char* text, const char* const* separators, int count, bool includeEmpty);

} // namespace counterstrikesharp::tier0own
