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

// The Linux side of the tier0 shim (core/tier0_shim.h): every tier0 symbol the core uses, defined here with the core's
// hidden visibility. Functions whose tier0 behaviour the engine relies on (formatting and parsing it sees through our
// ConVars and KeyValues, logging, the command line) are table rows: a trampoline jumping through a slot this file fills
// at load, with tier0's export or else the own fallback (the logging rows take theirs together: a channel that falls
// back takes the logging functions with it). The rest is own code, including the Utl type members.

#include <dlfcn.h>
#include <malloc.h>
#include <pthread.h>
#include <unistd.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "core/tier0_own.h"
#include "core/tier0_shim.h"

#include "color.h"
#include "mathlib/vector.h"
#include "mathlib/vector2d.h"
#include "mathlib/vector4d.h"
#include "mathlib/vectorws.h"
#include "tier0/buffer_string.h"
#include "tier0/dbg.h"
#include "tier0/icommandline.h"
#include "tier0/logging.h"
#include "tier0/memalloc.h"
#include "tier0/platform.h"
#include "tier0/splitstring.h"
#include "tier0/threadtools.h"
#include "tier0/tier0_strtools.h"
#include "tier0/utlbuffer.h"
#include "tier0/utlrbtree.h"
#include "tier0/utlstring.h"
#include "tier0/utlvectormemory.h"

using namespace counterstrikesharp;

// A row's slot until it resolves. Only a row without fallback stays here, and then Load() refuses to start. A function
// pointer, not void*, so that the slots are constant-initialized and the load-time constructor's writes stay.
extern "C" __attribute__((visibility("hidden"))) long css_tier0_unresolved() { return 0; }
using Slot = long (*)();

#define CSSHARP_TIER0_TRAMPOLINE(id, fallback, first, ...)                                                                       \
    extern "C"                                                                                                                   \
    {                                                                                                                            \
        __attribute__((visibility("hidden"), used)) Slot css_tier0_slot_##id = &css_tier0_unresolved;                            \
    }                                                                                                                            \
    asm(".pushsection .text\n.globl " first "\n.hidden " first "\n.type " first ",@function\n" first ":\n.cfi_startproc\n\tjmp " \
        "*css_tier0_slot_" #id "(%rip)\n.cfi_endproc\n.size " first ",.-" first "\n.popsection\n");
CSSHARP_TIER0_FUNCTIONS(CSSHARP_TIER0_TRAMPOLINE)

IMemAlloc* g_pMemAlloc;
LoggingChannelID_t LOG_CONSOLE = -1;
LoggingChannelID_t LOG_GENERAL = -1;

ICommandLine::~ICommandLine() {}

// Own code for the tier0 functions that are libc, error paths, or equivalent to tier0's.
void V_tier0_memcpy(void* dest, const void* src, size_t count) { std::memcpy(dest, src, count); }
void V_tier0_memmove(void* dest, const void* src, size_t count) { std::memmove(dest, src, count); }
int V_tier0_strcmp(const char* s1, const char* s2) { return std::strcmp(s1, s2); }
int V_tier0_strlen(const char* str) { return static_cast<int>(std::strlen(str)); }
int V_stricmp_fast(const char* s1, const char* s2) { return strcasecmp(s1, s2); }
int _V_strnicmp_fast(const char* s1, const char* s2, int n) { return n <= 0 ? 0 : strncasecmp(s1, s2, n); }

void _V_strncpy(char* pDest, const char* pSrc, int maxLen)
{
    if (maxLen <= 0) return;
    const size_t length = strnlen(pSrc, maxLen - 1);
    std::memcpy(pDest, pSrc, length);
    pDest[length] = '\0';
}

int V_snprintf(char* pDest, int destLen, const char* pFormat, ...)
{
    va_list args;
    va_start(args, pFormat);
    const int length = std::vsnprintf(pDest, destLen > 0 ? destLen : 0, pFormat, args);
    va_end(args);
    return destLen > 0 && length >= destLen ? destLen - 1 : length;
}

ThreadId_t ThreadGetCurrentId() { return static_cast<ThreadId_t>(pthread_self()); }

bool Plat_IsInDebugSession()
{
    std::ifstream status("/proc/self/status");
    for (std::string line; std::getline(status, line);)
        if (line.rfind("TracerPid:", 0) == 0) return std::atoi(line.c_str() + 10) != 0;
    return false;
}

void Plat_ExitProcess(int nCode)
{
    std::fflush(nullptr);
    _exit(nCode);
}

void Plat_FatalError(const char* pMsg, ...)
{
    va_list args;
    va_start(args, pMsg);
    std::vfprintf(stderr, pMsg, args);
    va_end(args);
    std::abort();
}

void Plat_NonFatalErrorFunc(const char* pMsg, ...)
{
    char text[1024];
    va_list args;
    va_start(args, pMsg);
    std::vsnprintf(text, sizeof(text), pMsg, args);
    va_end(args);
    Warning("%s", text);
}

void UtlRBTree_FailedInsertDuplicate()
{
    Warning("Found existing value when inserting into tree - replacing existing value with new value. If this is intended behavior, "
            "use InsertOrReplace. If leaving existing values alone is intended, use InsertIfNotFound. If duplicate entries are "
            "intended, use InsertWithDupes.\n");
}

void UtlVectorMemory_FailedAllocation(int nTotalElements, int nNewElements)
{
    Plat_FatalError("Can't allocate %d elements, will overflow.  Current count %d elements\n", nNewElements, nTotalElements);
}

// The members of the Utl types the core uses (its own code and the SDK's convar.cpp, keyvalues3.cpp and
// CCommand::Tokenize): core/tier0_own.h has the logic, bound here to the SDK's declarations.
namespace {
const tier0own::Allocator kMemAlloc{
    [](size_t size) {
    return g_pMemAlloc->Alloc(size);
},
    [](void* memory, size_t size) {
    return g_pMemAlloc->Realloc(memory, size);
},
    [](void* memory) {
    g_pMemAlloc->Free(memory);
},
};

tier0own::BufferString& Own(CBufferString& string) { return reinterpret_cast<tier0own::BufferString&>(string); }
} // namespace

void CUtlString::Set(const char* pValue) { SetDirect(pValue, pValue != nullptr ? static_cast<int>(std::strlen(pValue)) : 0); }
void CUtlString::SetDirect(const char* pValue, int nChars) { tier0own::UtlStringSetDirect(m_pString, pValue, nChars, kMemAlloc); }
void CUtlString::Purge() { tier0own::UtlStringPurge(m_pString, kMemAlloc); }
void CUtlString::TrimLeft(const char* szTargets) { tier0own::UtlStringTrimLeft(m_pString, szTargets, kMemAlloc); }
bool CUtlString::IsEqual_FastCaseInsensitive(const char* src) const { return src == nullptr ? IsEmpty() : strcasecmp(Get(), src) == 0; }
bool CUtlString::operator==(const CUtlString& src) const { return std::strcmp(Get(), src.Get()) == 0; }

int CBufferString::Format(const char* pFormat, ...)
{
    va_list args;
    va_start(args, pFormat);
    const int length = tier0own::BufferStringFormatV(Own(*this), false, pFormat, args, kMemAlloc);
    va_end(args);
    return length;
}

int CBufferString::AppendFormat(const char* pFormat, ...)
{
    va_list args;
    va_start(args, pFormat);
    const int length = tier0own::BufferStringFormatV(Own(*this), true, pFormat, args, kMemAlloc);
    va_end(args);
    return length;
}

// shortcut: bIgnoreAlignment (tier0 then sizes the heap exactly) is ignored, as every caller passes false; honour it
// when one passes true.
const char* CBufferString::Insert(int nIndex, const char* pBuf, int nCount, bool)
{
    return tier0own::BufferStringInsert(Own(*this), nIndex, pBuf, nCount, kMemAlloc);
}

void CBufferString::Purge(int nAllocatedBytesToPreserve)
{
    static_assert(sizeof(CBufferString) == sizeof(tier0own::BufferString));
    static_assert(offsetof(CBufferString, m_nLength) == offsetof(tier0own::BufferString, length));
    static_assert(offsetof(CBufferString, m_nAllocatedSize) == offsetof(tier0own::BufferString, allocated));
    static_assert(offsetof(CBufferString, m_szString) == offsetof(tier0own::BufferString, local));
    tier0own::BufferStringPurge(Own(*this), nAllocatedBytesToPreserve, kMemAlloc);
}

CUtlBuffer::CUtlBuffer(int growSize, int initSize, BufferFlags_t nFlags)
    : m_Memory(growSize, initSize), m_Get(0), m_Put(0), m_Error(0), m_Flags(static_cast<unsigned char>(nFlags)), m_Reserved(0), m_nTab(0),
      m_nMaxPut(0), m_nOffset(0), m_GetOverflowFunc(&CUtlBuffer::GetOverflow), m_PutOverflowFunc(&CUtlBuffer::PutOverflow)
{
    // As tier0: an empty buffer (KeyValues3's m_BinaryData, which the engine fills) stays unallocated.
    // shortcut: initSize > 0 sizes the memory as CUtlLeanVector does, where tier0 takes g_pMemAlloc->GetSize and sets
    // the vector's count to it too; no caller passes one, mirror tier0 if one ever does.
    if (initSize == 0 || IsReadOnly()) return;
    m_nMaxPut = -1;
    AddNullTermination();
}

CUtlBuffer::CUtlBuffer(const void* pBuffer, int nSize, BufferFlags_t nFlags)
    : m_Memory(static_cast<unsigned char*>(const_cast<void*>(pBuffer)), nSize, nSize), m_Get(0), m_Put(0), m_Error(0),
      m_Flags(static_cast<unsigned char>(nFlags)), m_Reserved(0), m_nTab(0), m_nMaxPut(0), m_nOffset(0),
      m_GetOverflowFunc(&CUtlBuffer::GetOverflow), m_PutOverflowFunc(&CUtlBuffer::PutOverflow)
{
    if (IsReadOnly())
    {
        m_Put = m_nMaxPut = nSize;
        return;
    }
    m_nMaxPut = -1;
    AddNullTermination();
}

// The overflow functions the constructors install, so that the engine finds tier0's behaviour behind them too.
bool CUtlBuffer::GetOverflow(int) { return false; }

bool CUtlBuffer::PutOverflow(int nSize)
{
    if (m_Memory.IsExternallyAllocated() && (m_Flags & EXTERNAL_GROWABLE) == 0) return false;
    m_Memory.EnsureCapacity(m_Put - m_nOffset + nSize);
    return true;
}

void CUtlBuffer::AddNullTermination()
{
    if (m_Put <= m_nMaxPut) return;
    const int index = m_Put - m_nOffset;
    if (!IsReadOnly() && (m_Error & PUT_OVERFLOW) == 0 && index >= 0 && (index < Size() || (this->*m_PutOverflowFunc)(1)))
        static_cast<unsigned char*>(Base())[index] = 0;
    m_nMaxPut = m_Put;
}

// shortcut: skips whitespace and // comments whatever the buffer type, as tier0 does for text buffers (the only kind the
// core parses); honour binary buffers if a caller ever parses one.
int CUtlBuffer::ParseToken(const characterset_t* pBreaks, char* pTokenBuf, int nMaxLen, bool bParseComments)
{
    const bool wasValid = IsValid();
    bool overflowed = !wasValid;
    int get = m_Get - m_nOffset;
    const int end = std::min(m_nMaxPut - m_nOffset, Size());
    const int length =
        tier0own::ParseToken(static_cast<const char*>(Base()), end, get, overflowed, pBreaks->set, pTokenBuf, nMaxLen, bParseComments);
    m_Get = get + m_nOffset;
    if (wasValid && overflowed) m_Error |= GET_OVERFLOW;
    return length;
}

void CSplitString::Split(const char* pString, int stringSize, const char** pSeparators, int nSeparators, bool include_empty)
{
    const int size = stringSize < 0 ? static_cast<int>(std::strlen(pString)) : stringSize;
    m_nBufferSize = std::max(size + 1, 32);
    m_szBuffer = new char[m_nBufferSize];
    std::memcpy(m_szBuffer, pString, size);
    m_szBuffer[size] = '\0';
    for (char* piece : tier0own::Split(m_szBuffer, pSeparators, nSeparators, include_empty))
        AddToTail(piece);
}

namespace {

// The fallbacks of the table's rows with fallback (FALLBACK, LOGGING), with the SDK's signatures (Checked compares them).
namespace own {

// shortcut: reads /proc/self/cmdline once and ignores CreateCmdLine/AppendParm; track them if a fallback ever carries a release.
class ProcCommandLine final : public ICommandLine
{
  public:
    ProcCommandLine()
    {
        std::ifstream file("/proc/self/cmdline", std::ios::binary);
        for (std::string arg; std::getline(file, arg, '\0');)
            m_args.push_back(arg);
        for (const auto& arg : m_args)
        {
            m_parms.push_back(arg.c_str());
            m_line += (m_line.empty() ? "" : " ") + arg;
        }
        m_parms.push_back(nullptr);
    }

    void CreateCmdLine(const char*) override {}
    void CreateCmdLine(int, char**) override {}
    void CreateCmdLinePrependAppName(const char*) override {}
    const char* CheckParm(CUtlStringToken param, const char** ppszValue) const override
    {
        const int index = FindParm(param);
        if (ppszValue != nullptr) *ppszValue = index > 0 ? Next(index) : nullptr;
        return index > 0 ? GetParm(index) : nullptr;
    }
    bool HasParm(CUtlStringToken param) const override { return FindParm(param) > 0; }
    int ParmCount() const override { return static_cast<int>(m_args.size()); }
    int FindParm(CUtlStringToken param, int startIdx = -1) const override
    {
        for (int i = std::max(startIdx + 1, 1); i < ParmCount(); i++)
            if (CUtlStringToken(m_parms[i]) == param) return i;
        return 0;
    }
    const char* GetParm(int nIndex) const override { return nIndex >= 0 && nIndex < ParmCount() ? m_parms[nIndex] : ""; }
    const char* ParmValue(CUtlStringToken param, const char* pDefaultVal) const override
    {
        const char* value = Next(FindParm(param));
        return value != nullptr ? value : pDefaultVal;
    }
    int ParmValue(CUtlStringToken param, int nDefaultVal) const override
    {
        const char* value = Next(FindParm(param));
        return value != nullptr ? std::atoi(value) : nDefaultVal;
    }
    float ParmValue(CUtlStringToken param, float flDefaultVal) const override
    {
        const char* value = Next(FindParm(param));
        return value != nullptr ? static_cast<float>(std::atof(value)) : flDefaultVal;
    }
    bool ParmValue(CUtlStringToken param, const char* pDefaultVal, CBufferString* bufOut) override
    {
        const char* value = Next(FindParm(param));
        if (bufOut != nullptr) bufOut->Format("%s", value != nullptr ? value : pDefaultVal != nullptr ? pDefaultVal : "");
        return value != nullptr;
    }
    const char** GetParms() const override { return const_cast<const char**>(m_parms.data()); }
    const char* GetCmdLine() const override { return m_line.c_str(); }
    void AppendParm(const char*, const char*) override {}
    bool IsWellInitialized() const override { return ParmCount() > 1; }
    const char* GetParmBuffer() override { return m_line.c_str(); }
    const char* CheckParmUnrestricted(CUtlStringToken param, const char** ppszValue) const override { return CheckParm(param, ppszValue); }
    bool HasParmUnrestricted(CUtlStringToken param) const override { return HasParm(param); }
    int FindParmUnrestricted(CUtlStringToken param, int startIdx) const override { return FindParm(param, startIdx); }
    const char* ParmValueUnrestricted(CUtlStringToken param, const char* pDefaultVal) const override
    {
        return ParmValue(param, pDefaultVal);
    }
    int ParmValueUnrestricted(CUtlStringToken param, int nDefaultVal) const override { return ParmValue(param, nDefaultVal); }
    float ParmValueUnrestricted(CUtlStringToken param, float flDefaultVal) const override { return ParmValue(param, flDefaultVal); }
    bool ParmValueUnrestricted(CUtlStringToken param, const char* pDefaultVal, CBufferString* bufOut) override
    {
        return ParmValue(param, pDefaultVal, bufOut);
    }

  private:
    // The value after parameter index, or null when it is absent or another parameter.
    const char* Next(int index) const
    {
        if (index <= 0 || index + 1 >= ParmCount()) return nullptr;
        const char* value = m_parms[index + 1];
        return value[0] == '-' || value[0] == '+' ? nullptr : value;
    }

    std::vector<std::string> m_args;
    std::vector<const char*> m_parms;
    std::string m_line;
};

ICommandLine* CommandLine()
{
    static auto* commandLine = new ProcCommandLine();
    return commandLine;
}

// The game directory is the one holding bin/linuxsteamrt64/cs2.
const char* Plat_GetGameDirectory(int)
{
    static const std::string directory = [] {
        char path[4096] = {};
        const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
        std::string exe(path, length > 0 ? length : 0);
        for (int up = 0; up < 3 && exe.find('/') != std::string::npos; up++)
            exe.erase(exe.rfind('/'));
        return exe;
    }();
    return directory.c_str();
}

double Plat_FloatTime()
{
    const auto now = [] {
        timespec time{};
        clock_gettime(CLOCK_MONOTONIC, &time);
        return static_cast<double>(time.tv_sec) + static_cast<double>(time.tv_nsec) / 1e9;
    };
    static const double start = now();
    return now() - start;
}

// shortcut: the logging fallbacks print every channel and severity to stdout, not the console; route them to Metamod's
// console if one ever carries a release.
void Print(const char* format, va_list args)
{
    std::vprintf(format, args);
    std::fflush(stdout);
}

void Msg(const char* pMsg, ...)
{
    va_list args;
    va_start(args, pMsg);
    Print(pMsg, args);
    va_end(args);
}

void Warning(const char* pMsg, ...)
{
    va_list args;
    va_start(args, pMsg);
    Print(pMsg, args);
    va_end(args);
}

void ConMsg(const char* pMsg, ...)
{
    va_list args;
    va_start(args, pMsg);
    Print(pMsg, args);
    va_end(args);
}

LoggingResponse_t LoggingSystem_Log(LoggingChannelID_t, LoggingSeverity_t, const char* pMessageFormat, ...)
{
    va_list args;
    va_start(args, pMessageFormat);
    Print(pMessageFormat, args);
    va_end(args);
    return LR_CONTINUE;
}

bool LoggingSystem_IsChannelEnabled(LoggingChannelID_t, LoggingSeverity_t) { return true; }

void* UtlVectorMemory_Alloc(void* pMem, bool bRealloc, int nNewSize, int nOldSize)
{
    if (bRealloc) return g_pMemAlloc->Realloc(pMem, nNewSize);
    void* memory = g_pMemAlloc->Alloc(nNewSize);
    if (memory != nullptr && pMem != nullptr) std::memcpy(memory, pMem, std::min(nNewSize, nOldSize));
    return memory;
}

int UtlVectorMemory_CalcNewAllocationCount(int nAllocationCount, int nGrowSize, int nNewSize, int nBytesItem)
{
    return tier0own::CalcNewAllocationCount(nAllocationCount, nGrowSize, nNewSize, nBytesItem);
}

int64 V_atoi(const char* str) { return tier0own::Atoi(str); }

int V_CompareNameWithWildcards(const char* wildcarded_string, const char* compare_to, bool case_sensitive)
{
    return tier0own::CompareNameWithWildcards(wildcarded_string, compare_to, case_sensitive);
}

void V_FloatToString_Unsafe(float value, char* pOut) { tier0own::FloatToString(value, pOut); }
void V_DoubleToString_Unsafe(double value, char* pOut) { tier0own::DoubleToString(value, pOut); }

bool V_StringToBool(const char* buf, bool default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return tier0own::StringToBool(buf, default_value, successful, remainder, flags);
}

template <typename T> T Signed(const char* buf, T default_value, bool* successful, char** remainder, uint flags)
{
    return static_cast<T>(tier0own::StringToSigned(buf, default_value, std::numeric_limits<T>::min(), std::numeric_limits<T>::max(),
                                                   successful, remainder, flags));
}

template <typename T> T Unsigned(const char* buf, T default_value, bool* successful, char** remainder, uint flags)
{
    return static_cast<T>(tier0own::StringToUnsigned(buf, default_value, std::numeric_limits<T>::max(), successful, remainder, flags));
}

int16 V_StringToInt16(const char* buf, int16 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Signed(buf, default_value, successful, remainder, flags);
}
uint16 V_StringToUint16(const char* buf, uint16 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Unsigned(buf, default_value, successful, remainder, flags);
}
int32 V_StringToInt32(const char* buf, int32 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Signed(buf, default_value, successful, remainder, flags);
}
uint32 V_StringToUint32(const char* buf, uint32 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Unsigned(buf, default_value, successful, remainder, flags);
}
int64 V_StringToInt64(const char* buf, int64 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Signed(buf, default_value, successful, remainder, flags);
}
uint64 V_StringToUint64(const char* buf, uint64 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return Unsigned(buf, default_value, successful, remainder, flags);
}
float32 V_StringToFloat32(const char* buf, float32 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return tier0own::StringToFloat32(buf, default_value, successful, remainder, flags);
}
float64 V_StringToFloat64(const char* buf, float64 default_value, bool* successful, char** remainder, uint flags, IErrorListener*)
{
    return tier0own::StringToFloat64(buf, default_value, successful, remainder, flags);
}

void V_StringToVector(const char* buf, Vector& out_vec, bool* successful, char**, uint, IErrorListener*)
{
    tier0own::StringToFloats(buf, out_vec.Base(), 3, successful);
}
void V_StringToVector2D(const char* buf, Vector2D& out_vec, bool* successful, char**, uint, IErrorListener*)
{
    tier0own::StringToFloats(buf, out_vec.Base(), 2, successful);
}
void V_StringToVector4D(const char* buf, Vector4D& out_vec, bool* successful, char**, uint, IErrorListener*)
{
    tier0own::StringToFloats(buf, out_vec.Base(), 4, successful);
}
void V_StringToVectorWS(const char* buf, VectorWS& out_vecws, bool* successful, char**, uint, IErrorListener*)
{
    tier0own::StringToFloats(buf, out_vecws.Base(), 3, successful);
}
void V_StringToQAngle(const char* buf, QAngle& out_ang, bool* successful, char**, uint, IErrorListener*)
{
    tier0own::StringToFloats(buf, out_ang.Base(), 3, successful);
}
void V_StringToColor(const char* buf, Color& out_clr, bool* successful, char**, uint, IErrorListener*)
{
    std::uint8_t rgba[4];
    tier0own::StringToColor(buf, rgba, successful);
    out_clr.SetColor(rgba[0], rgba[1], rgba[2], rgba[3]);
}

} // namespace own

// Compiles only when own's fallback has the type of the SDK's declaration (for an overloaded name, of one of them).
template <typename F> void* Checked(F*, F* own) { return reinterpret_cast<void*>(own); }

#define CSSHARP_TIER0_FALLBACK_FUNCTION_FALLBACK(id)       Checked(&::id, &own::id)
#define CSSHARP_TIER0_FALLBACK_DATA_FALLBACK(id)           static_cast<void*>(&::id)
#define CSSHARP_TIER0_FALLBACK_FUNCTION_LOGGING(id)        CSSHARP_TIER0_FALLBACK_FUNCTION_FALLBACK(id)
#define CSSHARP_TIER0_FALLBACK_DATA_LOGGING(id)            CSSHARP_TIER0_FALLBACK_DATA_FALLBACK(id)
#define CSSHARP_TIER0_FALLBACK_FUNCTION_NONE(id)           nullptr
#define CSSHARP_TIER0_FALLBACK_DATA_NONE(id)               nullptr
#define CSSHARP_TIER0_FUNCTION_FALLBACK(id, fallback, ...) CSSHARP_TIER0_FALLBACK_FUNCTION_##fallback(id),
#define CSSHARP_TIER0_DATA_FALLBACK(id, fallback, ...)     CSSHARP_TIER0_FALLBACK_DATA_##fallback(id),
#define CSSHARP_TIER0_SLOT(id, fallback, ...)              &css_tier0_slot_##id,

// Where nothing provides g_pMemAlloc: malloc, so that static initialization survives until Load() refuses to start.
// IMemAlloc's destructor is private, so this is not derived from it but declares the same virtual functions in the same
// order (the same vtable), and g_pMemAlloc points at it.
// shortcut: aligned reallocation copies by usable size and the statistics calls do nothing; it only lives until Load().
class RefusalAllocator final
{
  public:
    virtual ~RefusalAllocator() = default;
    virtual void* Alloc(size_t nSize) { return std::malloc(nSize); }
    virtual void* Realloc(void* pMem, size_t nSize) { return std::realloc(pMem, nSize); }
    virtual void Free(void* pMem) { std::free(pMem); }
    virtual void* AllocAligned(size_t nSize, size_t align)
    {
        void* memory = nullptr;
        return posix_memalign(&memory, std::max(align, sizeof(void*)), nSize) == 0 ? memory : nullptr;
    }
    virtual void* ReallocAligned(void* pMem, size_t nSize, size_t align)
    {
        void* memory = AllocAligned(nSize, align);
        if (memory != nullptr && pMem != nullptr) std::memcpy(memory, pMem, std::min(nSize, malloc_usable_size(pMem)));
        std::free(pMem);
        return memory;
    }
    virtual void FreeAligned(void* pMem) { std::free(pMem); }
    virtual void* AllocDbg(size_t nSize) { return Alloc(nSize); }
    virtual void* ReallocDbg(void* pMem, size_t nSize) { return Realloc(pMem, nSize); }
    virtual void FreeDbg(void* pMem) { Free(pMem); }
    virtual void* AllocAlignedDbg(size_t nSize, size_t align) { return AllocAligned(nSize, align); }
    virtual void* ReallocAlignedDbg(void* pMem, size_t nSize, size_t align) { return ReallocAligned(pMem, nSize, align); }
    virtual void FreeAlignedDbg(void* pMem) { Free(pMem); }
    virtual void* RegionAlloc(uint8, size_t nSize) { return Alloc(nSize); }
    virtual void RegionFree(uint8, void* pMem) { Free(pMem); }
    virtual void* RegionAllocAligned(uint8, size_t nSize, size_t align) { return AllocAligned(nSize, align); }
    virtual void RegionFreeAligned(uint8, void* pMem) { Free(pMem); }
    virtual size_t GetSize(void* pMem) { return malloc_usable_size(pMem); }
    virtual size_t GetSizeAligned(void* pMem) { return malloc_usable_size(pMem); }
    virtual void DumpStats(const char*) {}
    virtual int unk001() { return 0; }
    virtual void unk002() {}
    virtual void* LockAllocStatsForCurrentStack(uint32&, bool) { return nullptr; }
    virtual void* LockAllocStats(uint32) { return nullptr; }
    virtual void UnlockAllocStats(uint32) {}
    virtual void CompactOnFail() {}
    virtual void ReportFailedAllocation(size_t) {}
    virtual void* MemSetDbg(void* pMem, size_t, MemoryInfoState) { return pMem; }
    virtual bool IsInDebugMode(MemoryInfoState) { return false; }
    virtual MemoryState GetMemoryState(void*) { return MemoryState_Unknown; }
    virtual MemoryState ReportBadMemory(void*, MemoryState state) { return state; }
    virtual MemoryDebugType GetMemoryDebugType() { return MemoryDebugType{}; }
    virtual size_t SetTotalAllocationSize(size_t) { return 0; }
    virtual size_t SetAllocationLimitSize(size_t) { return 0; }
    virtual void GetAllocatorDescription(CBufferString&) {}
    virtual bool IsStackStatsPoolsDisabled() { return true; }
    virtual bool IsStackStatsEnabled() { return false; }
    virtual int GetAllocAttributes(void*) { return 0; }
    virtual void SetAllocAttributes(void*, MemAllocAttribute_t, int) {}
    virtual bool unk101(void*) { return false; }
    virtual void* AllocRaw(size_t nSize) { return Alloc(nSize); }
    virtual void* ReallocRaw(void* pMem, size_t nSize) { return Realloc(pMem, nSize); }
    virtual void FreeRaw(void* pMem) { Free(pMem); }
    virtual size_t GetSizeRaw(void* pMem) { return GetSize(pMem); }
};

// Whether the comma-separated list names name (core/tier0_shim.h's debug switch). Allocates nothing: it runs before
// g_pMemAlloc is set.
bool Listed(std::string_view list, std::string_view name)
{
    while (true)
    {
        const size_t end = list.find(',');
        if (list.substr(0, end) == name) return true;
        if (end == std::string_view::npos) return false;
        list.remove_prefix(end + 1);
    }
}

// Before every other static initializer of the core: memoverride.cpp's operator new goes through g_pMemAlloc, so it is
// set before anything here allocates (dlopen and dlsym use libc's malloc). Priority 100 (the implementation's range, of
// which the core links none) because protobuf's static initializers that allocate run at 101, the first user priority,
// and ties run in link order.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wprio-ctor-dtor"
__attribute__((constructor(100))) void ResolveTier0()
{
    void* tier0 = dlopen("libtier0.so", RTLD_NOW | RTLD_NOLOAD);
    // Two pointers, so that std::function stores the lambda inline instead of allocating.
    const char* hidden = std::getenv("CSSHARP_TIER0_HIDE");
    const tier0::Lookup lookup = [tier0, hidden](const char* name) {
        return tier0 != nullptr && (hidden == nullptr || !Listed(hidden, name)) ? dlsym(tier0, name) : nullptr;
    };

    // The same names as the table's row, so that the row's copy below never swaps allocators under live allocations.
    IMemAlloc** memAlloc = nullptr;
    for (const char* name : { CSSHARP_TIER0_MEMALLOC_NAMES })
        if (memAlloc == nullptr) memAlloc = static_cast<IMemAlloc**>(lookup(name));
    static RefusalAllocator refusal;
    g_pMemAlloc = memAlloc != nullptr ? *memAlloc : reinterpret_cast<IMemAlloc*>(&refusal);

    const std::vector<void*> fallbacks{ CSSHARP_TIER0_FUNCTIONS(CSSHARP_TIER0_FUNCTION_FALLBACK)
                                            CSSHARP_TIER0_DATA(CSSHARP_TIER0_DATA_FALLBACK) };
    Slot* slots[]{ CSSHARP_TIER0_FUNCTIONS(CSSHARP_TIER0_SLOT) };
    const auto& rows = tier0::Rows();
    const auto resolutions = tier0::Resolve(rows, fallbacks, lookup);

    for (size_t i = 0; i < std::size(slots); i++)
        if (resolutions[i].address != nullptr) *slots[i] = reinterpret_cast<Slot>(resolutions[i].address);
    size_t data = std::size(slots);
#define CSSHARP_TIER0_APPLY_DATA(id, fallback, ...)                                                            \
    if (resolutions[data].address != nullptr) ::id = *static_cast<decltype(::id)*>(resolutions[data].address); \
    data++;
    CSSHARP_TIER0_DATA(CSSHARP_TIER0_APPLY_DATA)

    tier0::Boot().carried = tier0::FormatCarried(rows, resolutions);
    tier0::Boot().missing = tier0::FormatMissing(rows, resolutions);
}
#pragma GCC diagnostic pop

} // namespace
