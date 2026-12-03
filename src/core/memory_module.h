/**
 * =============================================================================
 * CS2Fixes
 * Copyright (C) 2023 Source2ZE
 * =============================================================================
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License, version 3.0, as published by the
 * Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once
#include <cstdio>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#if __linux__
#include <link.h>
#endif

#include "core/elf_relocations.h"
#include "core/rtti_vtable.h"
#include "core/vtable_fingerprint.h"
#include "interface.h"
#include "tier0/tier0_strtools.h"
#undef snprintf

namespace counterstrikesharp::modules {

struct Section
{
    std::string m_szName;
    void* m_pBase;
    size_t m_iSize;
};

class SignatureIterator
{
  public:
    SignatureIterator(void* pBase, size_t iSize, const byte* pSignature, size_t iSigLength)
        : m_pBase((byte*)pBase), m_iSize(iSize), m_pSignature(pSignature), m_iSigLength(iSigLength)
    {
        m_pCurrent = m_pBase;
    }

    void* FindNext(bool allowWildcard)
    {
        for (size_t i = 0; i < m_iSize; i++)
        {
            size_t Matches = 0;
            while (*(m_pCurrent + i + Matches) == m_pSignature[Matches] || (allowWildcard && m_pSignature[Matches] == '\x2A'))
            {
                Matches++;
                if (Matches == m_iSigLength)
                {
                    m_pCurrent += i + 1;
                    return m_pCurrent - 1;
                }
            }
        }

        return nullptr;
    }

  private:
    byte* m_pBase;
    size_t m_iSize;
    const byte* m_pSignature;
    size_t m_iSigLength;
    byte* m_pCurrent;
};

// A read-only mapping of a whole file; empty if it cannot be mapped. Unmapped on destruction.
class MappedFile
{
  public:
    explicit MappedFile(const std::string& path);
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    [[nodiscard]] std::span<const std::uint8_t> Bytes() const { return m_bytes; }

  private:
    std::span<const std::uint8_t> m_bytes{};
};

class CModule
{
  public:
#ifdef _WIN32
    CModule(std::string_view path, std::uint64_t base);
#else
    CModule(std::string_view path, struct dl_phdr_info* info);
#endif

    void* FindSignature(const char* signature);

    void* FindInterface(std::string_view name);

    void* FindSymbol(const std::string& name);

    // The class's primary vtable by RTTI, or nullptr (with a warning) if it is not found or ambiguous.
    void* FindVirtualTable(const std::string& name);

    // As FindVirtualTable, with the number of matching primary vtables (exact class name only, on Linux). Windows
    // reports at most one match: the first found, as before.
    rtti::VtableLookup LookupVirtualTable(const std::string& name);

    Section* GetSection(const std::string_view name)
    {
        for (auto& section : m_sections)
            if (section.m_szName == name) return &section;

        return nullptr;
    }

    [[nodiscard]] bool IsInitialized() const { return m_bInitialized; }

    // Executable segments as scanned for signatures, at their live addresses: the module file's own copy of each, so
    // inline detours in memory never hide a signature, or the loaded bytes where the file has no matching copy (built on
    // first use).
    const std::vector<vtable::CodeSegment>& GetSegments();

    // Every word the dynamic loader relocated in this module, with the value it wrote: original vtable slots, even
    // where someone patched them since (Linux; built on first use; empty on Windows).
    const elf::RelocatedWords& Relocations();

    std::string m_pszModule{};
    std::string m_pszPath{};
    void* m_base{}; // Windows only
    std::size_t m_size{}; // Windows only: SizeOfImage

  private:
    bool m_bInitialized{};
    std::vector<vtable::CodeSegment> m_vecSegments{}; // loaded bytes until GetSegments points them at m_file
    std::optional<MappedFile> m_file{};
    std::once_flag m_fileMapped;
    std::vector<Section> m_sections{};
    std::uintptr_t m_baseAddress{};
    elf::DynamicTables m_dynamicTables{};
    std::optional<elf::RelocatedWords> m_relocations{};
    std::unordered_map<std::string, std::uintptr_t> _symbols{};
    std::unordered_map<std::string, std::uintptr_t> _interfaces{};
    using fnCreateInterface = void* (*)(const char*);
    fnCreateInterface m_fnCreateInterface{};

#ifdef _WIN32
    void DumpSymbols();
#else
    void DumpSymbols(ElfW(Dyn) * dyn);
#endif
};

} // namespace counterstrikesharp::modules
