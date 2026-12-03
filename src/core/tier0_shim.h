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

// The tier0 shim (ADR-0007): on Linux the core has no NEEDED entry on libtier0.so. Each tier0 symbol it uses is defined
// in-tree with hidden visibility, either as own code (core/tier0_linux.cpp) or as a row of the table below: a trampoline
// (functions) or a variable (data) filled once at load from the already-loaded libtier0.so, by the first of the row's
// names it exports. A re-mangling is one more name. A row with a fallback runs own code when no name resolves; a row
// without one makes the core refuse to start. Pure (no SDK, no dlsym), so tests/native covers the resolution.
// shortcut: Linux only; Windows keeps its static tier0.lib import until the delay-load ticket (E10).

#include <functional>
#include <string>
#include <string_view>
#include <vector>

// X(id, fallback, names...). fallback is FALLBACK or NONE. id is the C++ name of a FALLBACK row's function or variable
// (tier0_linux.cpp checks its fallback against the SDK's declaration); names[0] is the symbol the SDK headers produce.
#define CSSHARP_TIER0_FUNCTIONS(X)                                                                                \
    X(CommandLine, FALLBACK, "CommandLine")                                                                       \
    X(Plat_GetGameDirectory, FALLBACK, "Plat_GetGameDirectory")                                                   \
    X(Plat_FloatTime, FALLBACK, "Plat_FloatTime")                                                                 \
    X(Msg, FALLBACK, "Msg")                                                                                       \
    X(Warning, FALLBACK, "Warning")                                                                               \
    X(ConMsg, FALLBACK, "_Z6ConMsgPKcz")                                                                          \
    X(LoggingSystem_Log, FALLBACK, "LoggingSystem_Log")                                                           \
    X(LoggingSystem_IsChannelEnabled, FALLBACK, "LoggingSystem_IsChannelEnabled")                                 \
    X(UtlVectorMemory_Alloc, FALLBACK, "UtlVectorMemory_Alloc")                                                   \
    X(UtlVectorMemory_CalcNewAllocationCount, FALLBACK, "UtlVectorMemory_CalcNewAllocationCount")                 \
    X(V_atoi, FALLBACK, "V_atoi")                                                                                 \
    X(V_CompareNameWithWildcards, FALLBACK, "V_CompareNameWithWildcards")                                         \
    X(V_FloatToString_Unsafe, FALLBACK, "V_FloatToString_Unsafe")                                                 \
    X(V_DoubleToString_Unsafe, FALLBACK, "V_DoubleToString_Unsafe")                                               \
    X(V_StringToBool, FALLBACK, "V_StringToBool")                                                                 \
    X(V_StringToInt16, FALLBACK, "V_StringToInt16")                                                               \
    X(V_StringToUint16, FALLBACK, "V_StringToUint16")                                                             \
    X(V_StringToInt32, FALLBACK, "V_StringToInt32")                                                               \
    X(V_StringToUint32, FALLBACK, "V_StringToUint32")                                                             \
    X(V_StringToInt64, FALLBACK, "V_StringToInt64")                                                               \
    X(V_StringToUint64, FALLBACK, "V_StringToUint64")                                                             \
    X(V_StringToFloat32, FALLBACK, "V_StringToFloat32")                                                           \
    X(V_StringToFloat64, FALLBACK, "V_StringToFloat64")                                                           \
    X(V_StringToVector, FALLBACK, "V_StringToVector")                                                             \
    X(V_StringToVector2D, FALLBACK, "V_StringToVector2D")                                                         \
    X(V_StringToVector4D, FALLBACK, "V_StringToVector4D")                                                         \
    X(V_StringToVectorWS, FALLBACK, "V_StringToVectorWS")                                                         \
    X(V_StringToQAngle, FALLBACK, "V_StringToQAngle")                                                             \
    X(V_StringToColor, FALLBACK, "V_StringToColor")                                                               \
    /* Own types replace these in ticket 05. */                                                                   \
    X(CUtlString_Set, NONE, "_ZN10CUtlString3SetEPKc")                                                            \
    X(CUtlString_SetDirect, NONE, "_ZN10CUtlString9SetDirectEPKci")                                               \
    X(CUtlString_Purge, NONE, "_ZN10CUtlString5PurgeEv")                                                          \
    X(CUtlString_TrimLeft, NONE, "_ZN10CUtlString8TrimLeftEPKc")                                                  \
    X(CUtlString_IsEqual_FastCaseInsensitive, NONE, "_ZNK10CUtlString27IsEqual_FastCaseInsensitiveEPKc")          \
    X(CUtlString_Equals, NONE, "_ZNK10CUtlStringeqERKS_")                                                         \
    X(CBufferString_Format, NONE, "_ZN13CBufferString6FormatEPKcz")                                               \
    X(CBufferString_AppendFormat, NONE, "_ZN13CBufferString12AppendFormatEPKcz")                                  \
    X(CBufferString_Insert, NONE, "_ZN13CBufferString6InsertEiPKcib")                                             \
    X(CBufferString_Purge, NONE, "_ZN13CBufferString5PurgeEi")                                                    \
    /* The flags argument was a plain int before the 2025-07 tier0. */                                            \
    X(CUtlBuffer_CUtlBuffer_Size, NONE, "_ZN10CUtlBufferC1EiiNS_13BufferFlags_tE", "_ZN10CUtlBufferC1Eiii")       \
    X(CUtlBuffer_CUtlBuffer_Memory, NONE, "_ZN10CUtlBufferC1EPKviNS_13BufferFlags_tE", "_ZN10CUtlBufferC1EPKvii") \
    X(CUtlBuffer_ParseToken, NONE, "_ZN10CUtlBuffer10ParseTokenEPK14characterset_tPcib")                          \
    X(CUtlBuffer_AddNullTermination, NONE, "_ZN10CUtlBuffer18AddNullTerminationEv")                               \
    X(CSplitString_Split, NONE, "_ZN12CSplitString5SplitEPKciPS1_ib")                                             \
    /* Engine bindings replace these in ticket 06. AG2 (Apr 2026) made the argument const. */                     \
    X(CAtomicMutex_AcquireLock, NONE, "_ZN12CAtomicMutex11AcquireLockEy")                                         \
    X(ThreadAtomicNotifyOne, NONE, "_Z21ThreadAtomicNotifyOnePKj", "_Z21ThreadAtomicNotifyOnePj")

// g_pMemAlloc is looked up before the table exists (the table allocates), by these names.
#define CSSHARP_TIER0_MEMALLOC_NAMES "g_pMemAlloc"

#define CSSHARP_TIER0_DATA(X)                          \
    X(g_pMemAlloc, NONE, CSSHARP_TIER0_MEMALLOC_NAMES) \
    X(LOG_CONSOLE, FALLBACK, "LOG_CONSOLE")            \
    X(LOG_GENERAL, FALLBACK, "LOG_GENERAL")

namespace counterstrikesharp::tier0 {

struct Row
{
    std::vector<const char*> names; // to try in order
    bool hasFallback = false;
};

// CSSHARP_TIER0_FUNCTIONS, then CSSHARP_TIER0_DATA, in table order.
const std::vector<Row>& Rows();

enum class Outcome
{
    Resolved, // by names[0]
    Alternative, // by a later name
    Fallback, // no name exported: own code
    Missing, // no name exported and no fallback
};

struct Resolution
{
    Outcome outcome = Outcome::Missing;
    const char* name = nullptr; // the name that resolved
    void* address = nullptr; // the export, the fallback, or null when missing
};

// The address of an export of libtier0.so, or null.
using Lookup = std::function<void*(const char* name)>;

// fallbacks[i] is rows[i]'s own code (null when it has none).
std::vector<Resolution> Resolve(const std::vector<Row>& rows, const std::vector<void*>& fallbacks, const Lookup& lookup);

// The startup report's tier0 block: one line per row resolved by an alternative name or carried by its fallback.
std::vector<std::string> FormatCarried(const std::vector<Row>& rows, const std::vector<Resolution>& resolutions);

// The one log line refusing start, naming every missing row without a fallback and the names tried; empty when none.
std::string FormatMissing(const std::vector<Row>& rows, const std::vector<Resolution>& resolutions);

// What this load resolved (filled before static initialization; empty where there is no shim, i.e. Windows).
struct BootReport
{
    std::vector<std::string> carried;
    std::string missing;
};
BootReport& Boot();

} // namespace counterstrikesharp::tier0
